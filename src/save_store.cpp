#include "ff6/io.hpp"
#include "ff6/saved_game.hpp"
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include "ff6/sha256.hpp"
#include <sys/file.h>
#ifdef __APPLE__
#include <stdio.h>
#include <sys/stat.h>
#endif
#include <system_error>
#include <unistd.h>
namespace ff6 {
namespace {
[[noreturn]] void fail(const char* operation) {
    throw std::system_error(errno, std::generic_category(), operation);
}
struct File {
    int fd = -1;
    explicit File(int value) : fd(value) {
        if (fd < 0)
            fail("Open save file");
    }
    ~File() {
        if (fd >= 0)
            ::close(fd);
    }
    File(const File&) = delete;
    File& operator=(const File&) = delete;
};
std::filesystem::path slot_path(const std::filesystem::path& folder, unsigned slot) {
    if (slot >= 3)
        throw std::out_of_range("Save slot must be 1–3");
    return folder / ("slot-" + std::to_string(slot + 1) + ".ff6save");
}
void write_and_flush(int fd, ByteView bytes) {
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const auto count = ::write(fd, bytes.data() + offset, bytes.size() - offset);
        if (count < 0 && errno == EINTR)
            continue;
        if (count < 0)
            fail("Write save file");
        if (count == 0)
            throw std::runtime_error("Save write made no progress");
        offset += static_cast<std::size_t>(count);
    }
    if (::fsync(fd) < 0)
        fail("Flush save file");
}
using Path = std::filesystem::path;
std::optional<Bytes> regular_bytes(const Path& path, std::size_t limit = 16384);

void check_file(const Path& path, const std::optional<Digest>& expected) {
    const auto bytes = regular_bytes(path);
    if (bytes.has_value() != expected.has_value() || (bytes && sha256(*bytes) != *expected))
        throw SaveChanged{};
}

bool present(const Path& path) {
    return std::filesystem::symlink_status(path).type() != std::filesystem::file_type::not_found;
}

// Only these reserved names can hold a file displaced by a Mac exchange.
// Never infer ownership or recency from random temporary files.
Path exchange_path(const Path& destination) {
    return destination.string() + ".exchange";
}

class StagedFile {
    std::string name_;

  public:
    StagedFile(const std::filesystem::path& destination, ByteView bytes)
        : name_(destination.string() + ".tmp-XXXXXX") {
        File file(::mkstemp(name_.data()));
        try {
            write_and_flush(file.fd, bytes);
            const int fd = file.fd;
            file.fd = -1;
            if (::close(fd) < 0)
                fail("Close save file");
        } catch (...) {
            ::unlink(name_.c_str());
            throw;
        }
    }
    StagedFile(const StagedFile&) = delete;
    StagedFile& operator=(const StagedFile&) = delete;
    ~StagedFile() {
        if (!name_.empty())
            ::unlink(name_.c_str());
    }
    void install(const std::filesystem::path& destination) {
        if (::rename(name_.c_str(), destination.c_str()) < 0)
            fail("Publish save file");
        name_.clear();
    }
    // The bank lock coordinates games, but a restore can bypass it. Never
    // replace a name that was absent, even if it appeared after inspection.
    void install_checked(const Path& destination, const std::optional<Digest>& expected) {
        install_checked(destination, expected, [] {});
    }
    void install_checked(const Path& destination, const std::optional<Digest>& expected,
                         auto verify) {
        if (!expected) {
            if (::link(name_.c_str(), destination.c_str()) < 0) {
                if (errno == EEXIST)
                    throw SaveChanged{};
                fail("Publish new save file");
            }
            return; // The destructor drops the temporary link.
        }
        check_file(destination, expected);
#ifdef __APPLE__
        // Keep the displaced file until its contents are verified. If an
        // external writer won the last race, return that file to its owner.
        // Reserve the recovery name *before* exchanging. No further rename
        // or disk space is needed to preserve a failed reversal.
        const auto exchange = exchange_path(destination);
        struct stat staged{};
        if (::lstat(name_.c_str(), &staged) < 0)
            fail("Inspect staged save");
        if (::link(name_.c_str(), exchange.c_str()) < 0)
            fail("Reserve save exchange");
        if (::renamex_np(exchange.c_str(), destination.c_str(), RENAME_SWAP) < 0) {
            const int error = errno;
            ::unlink(exchange.c_str());
            errno = error;
            if (error == ENOENT)
                throw SaveChanged{};
            fail("Exchange save file");
        }
        try {
            check_file(exchange, expected);
            verify();
        } catch (...) {
            struct stat installed{};
            if (::lstat(destination.c_str(), &installed) < 0 ||
                staged.st_dev != installed.st_dev || staged.st_ino != installed.st_ino ||
                ::renamex_np(exchange.c_str(), destination.c_str(), RENAME_SWAP) < 0) {
                throw std::runtime_error("Save exchange interrupted. Check recovery files");
            }
            if (::unlink(exchange.c_str()) < 0)
                fail("Finish reversed exchange");
            throw SaveChanged{};
        }
        if (::unlink(exchange.c_str()) < 0)
            throw SaveUncertain(errno, std::generic_category(), "Finish save exchange");
#else
        verify();
        install(destination);
#endif
    }
};

void lock_bank(int fd) {
    // The game thread also pumps events. Never wait here for another window.
    if (::flock(fd, LOCK_EX | LOCK_NB) < 0) {
        if (errno == EWOULDBLOCK)
            throw SaveBusy{};
        fail("Lock save folder");
    }
}

std::optional<Bytes> regular_bytes(const Path& path, std::size_t limit) {
    const auto status = std::filesystem::symlink_status(path);
    if (status.type() == std::filesystem::file_type::not_found)
        return {};
    if (!std::filesystem::is_regular_file(status))
        throw std::runtime_error("Expected a regular recovery file");
    return read_file(path, limit);
}

// One per slot, installed without replacement under the bank lock. Record
// the two possible primary identities and the backup bytes displaced by
// this rotation. A missing backup differs from an existing zero-byte file.
class Rotation {
    Path primary_, backup_, record_;
    Bytes header_;
    // Low bit retains the original journal layout. A guarded overwrite
    // cannot discard a clear backup until its final check has completed.
    static constexpr std::uint8_t had_backup = 1, guard_clear_backup = 2;

    void remove_record() const {
        if (::unlink(record_.c_str()) < 0)
            fail("Remove save recovery record");
    }

    void undo_backup(const Digest& rotated, bool existed, ByteView older) const {
        if (existed) {
            StagedFile(backup_, older).install_checked(backup_, rotated);
        } else {
            check_file(backup_, rotated);
            if (::unlink(backup_.c_str()) < 0)
                fail("Undo first backup");
        }
    }

  public:
    Rotation(const Path& path, unsigned slot, SaveBank bank)
        : primary_(path), backup_(path.string() + ".previous"),
          record_(path.string() + ".recovery"),
          header_{'F', 'F', '6', 'R', 1, static_cast<std::uint8_t>(slot),
                  static_cast<std::uint8_t>(bank)} {}

    std::optional<Path> exchange() const {
        const auto first = exchange_path(primary_), second = exchange_path(backup_);
        if (!present(first))
            return present(second) ? std::optional<Path>{second} : std::nullopt;
        if (present(second))
            throw std::runtime_error("Multiple interrupted save exchanges");
        return first;
    }

    bool pending() const {
        return present(record_) || exchange().has_value();
    }

    // Only reconcile a known state while holding the exclusive writer lock.
    // In particular, never replace a primary or guess which file is newest.
    void recover(std::optional<Bytes>* conflict = nullptr) const {
        constexpr std::size_t metadata = 8 + 3 * 32;
        const auto record = regular_bytes(record_, metadata + 16384);
        const auto displaced = exchange();
        if (!record && displaced)
            throw std::runtime_error("Unresolved save exchange");
        if (!record)
            return;
        const ByteView data = *record;
        if (data.size() < metadata || !std::ranges::equal(data.first(7), header_) ||
            (data[7] > had_backup && data[7] != (had_backup | guard_clear_backup)) ||
            (!data[7] && data.size() != metadata) ||
            !std::ranges::equal(data.last(32), sha256(data.first(data.size() - 32))))
            throw std::runtime_error("Invalid save recovery record");
        const auto before = data.subspan(8, 32);
        const auto after = data.subspan(40, 32);
        const auto older = data.subspan(72, data.size() - metadata);
        const auto primary = regular_bytes(primary_);
        const auto backup = regular_bytes(backup_);
        if (!primary || std::ranges::equal(before, after))
            throw std::runtime_error("Ambiguous save recovery");
        const auto now = sha256(*primary);
        const bool original = std::ranges::equal(now, before);
        const bool rotated = backup && std::ranges::equal(sha256(*backup), before);
        const bool intact = data[7] ? backup && std::ranges::equal(*backup, older) : !backup;
        if (displaced) {
            // A process exit can leave a reserved file on either side of
            // the swap. Only discard a proven staging file or a copy still
            // present in the pair or journal. Preserve every other version.
            const auto saved = regular_bytes(*displaced);
            if (!saved)
                throw SaveChanged{};
            bool known = false;
            if (*displaced == exchange_path(primary_)) {
                if (original && rotated) {
                    known = std::ranges::equal(sha256(*saved), after);
                } else if (std::ranges::equal(now, after) && rotated && *saved == *backup) {
                    // This looks like a completed save even when the last
                    // clear vanished and reversing our exchange failed.
                    // Until .exchange is removed the check is unconfirmed.
                    if (data[7] & guard_clear_backup) {
                        if (conflict)
                            conflict->emplace(older.begin(), older.end());
                        throw std::runtime_error("Unconfirmed clear backup replacement");
                    }
                    known = true;
                }
            } else if (original && data[7]) {
                known = (intact && *saved == *primary) ||
                        (rotated && std::ranges::equal(*saved, older));
            }
            if (!known)
                throw std::runtime_error("Conflicting save exchange");
            if (::unlink(displaced->c_str()) < 0)
                fail("Finish interrupted exchange");
        }
        if (original) {
            if (!intact) {
                if (!backup || *backup != *primary) {
                    // Someone replaced the backup after rotation. Never put
                    // our own file over it. The journal still holds the old one.
                    if (conflict && data[7])
                        conflict->emplace(older.begin(), older.end());
                    throw std::runtime_error("Backup changed during recovery");
                }
                undo_backup(now, data[7] != 0, older);
            }
        } else if (!std::ranges::equal(now, after) || !rotated) {
            throw std::runtime_error("Save changed during recovery");
        }
        remove_record();
    }

    void overwrite(StagedFile& current, ByteView previous, const SaveFiles& expected,
                   const Digest& next, bool guard_backup, auto verify_clear) const {
        StagedFile rotated(backup_, previous);
        check_file(primary_, expected.primary);
        const auto older = regular_bytes(backup_);
        // Also check the bytes about to go into the recovery record. An
        // external restore need not participate in the game's writer lock.
        if (older.has_value() != expected.backup.has_value() ||
            (older && sha256(*older) != *expected.backup))
            throw SaveChanged{};
        Bytes record = header_;
        std::uint8_t flags = older ? had_backup : 0;
        if (guard_backup)
            flags |= guard_clear_backup;
        record.push_back(flags);
        append(record, expected.primary.value());
        append(record, next);
        if (older)
            append(record, *older);
        append(record, sha256(record));
        write_new_file(record_, record);
        bool rotated_backup = false;
        try {
            verify_clear();
            check_file(primary_, expected.primary);
            rotated.install_checked(backup_, expected.backup);
            rotated_backup = true;
            current.install_checked(primary_, expected.primary, [&] {
                // The old primary is still available for immediate reversal.
                // A restore outside our lock may have changed another slot
                // or replaced the just-installed backup during the exchange.
                verify_clear();
                check_file(backup_, expected.primary);
            });
        } catch (const SaveChanged&) {
            // A restore can change the primary after rotating the backup.
            // Roll back only our own rotation. Recovery alone cannot infer
            // the outcome from an unrelated third primary.
            if (rotated_backup) {
                // Leave an externally restored backup in place. The older
                // backup remains in the journal until reviewed.
                undo_backup(*expected.primary, older.has_value(), older ? ByteView(*older) : ByteView{});
            }
            remove_record();
            throw;
        } catch (...) {
            // A second failure leaves the complete record for the next open.
            recover();
            throw;
        }
        // A cleanup error after publication must never trigger a second
        // rotation. The next opener can verify the finished pair.
        if (::unlink(record_.c_str()) < 0)
            throw SaveUncertain(errno, std::generic_category(), "Finish save rotation");
    }
};

// 0.6.57 used random hard-link names without transaction metadata. Never
// rename one over a known save. Expose a lone compatible candidate only
// as a read-only backup and leave conflicting candidates for inspection.
std::optional<Path> old_rollback(const Path& path) {
    const auto prefix = path.filename().string() + ".previous.tmp-";
    constexpr std::string_view suffix = ".rollback";
    std::optional<Path> result;
    if (!std::filesystem::is_directory(path.parent_path()))
        return {};
    for (const auto& file : std::filesystem::directory_iterator(path.parent_path())) {
        const auto name = file.path().filename().string();
        if (name.size() != prefix.size() + 6 + suffix.size() ||
            !name.starts_with(prefix) || !name.ends_with(suffix))
            continue;
        if (result)
            throw std::runtime_error("Multiple old save backups");
        result = file.path();
    }
    return result;
}
void publish(const std::filesystem::path& destination, ByteView bytes) {
    StagedFile(destination, bytes).install(destination);
}
} // namespace
SaveIssue save_io_issue(std::error_code error) {
    if (error == std::errc::permission_denied || error == std::errc::operation_not_permitted)
        return SaveIssue::permission;
    if (error == std::errc::read_only_file_system)
        return SaveIssue::read_only;
    if (error == std::errc::no_space_on_device
#ifdef EDQUOT
        || error == std::error_code(EDQUOT, std::generic_category())
#endif
    )
        return SaveIssue::no_space;
    if (error == std::errc::is_a_directory || error == std::errc::not_a_directory ||
        error == std::errc::no_such_file_or_directory || error == std::errc::file_exists ||
        error == std::errc::too_many_symbolic_link_levels)
        return SaveIssue::folder;
    return SaveIssue::unreadable;
}

SaveStore::SaveStore(std::filesystem::path folder, SaveBank bank, bool adventures_enabled)
    : folder_(std::move(folder)), bank_(bank), adventures_enabled_(adventures_enabled) {
    if (folder_.empty())
        throw std::invalid_argument("Save folder is empty");
    if (bank_ == SaveBank::advance)
        folder_ /= "Advance";
    else if (bank_ != SaveBank::vanilla || adventures_enabled_)
        throw std::invalid_argument("Invalid save bank");
}
void SaveStore::check_compatible(const SavedGame& game) const {
    if (game.advance && bank_ != SaveBank::advance)
        throw IncompatibleSave("This save belongs to the Advance bank");
    if (!game.advance && bank_ == SaveBank::advance)
        throw IncompatibleSave("Import this original save into the Advance bank first");
    if (game.advance && game.advance->requires_adventures && !adventures_enabled_)
        throw IncompatibleSave("This save requires Advance adventures", SaveIssue::adventures);
}
SaveSlot SaveStore::inspect_slot(unsigned index, bool saving, Bytes* current, bool reconcile) const {
    const auto path = slot_path(folder_, index);
    SaveSlot slot;
    bool unresolved = false;
    std::optional<Bytes> conflict;
    try {
        const Rotation rotation(path, index, bank_);
        if (reconcile && rotation.pending()) {
            if (bank_ == SaveBank::advance && std::filesystem::is_symlink(folder_))
                throw std::runtime_error("Invalid Advance save directory");
            File lock(::open((folder_ / ".save-lock").c_str(), O_CREAT | O_RDWR | O_NOFOLLOW, 0600));
            lock_bank(lock.fd);
            try {
                rotation.recover(&conflict);
            } catch (const std::exception&) {
                unresolved = true;
                // Never offer the staging file of an active writer. When
                // the journal identified no copy, inspect the reserved name
                // under the same exclusive lock.
                if (const auto candidate = rotation.exchange(); candidate && !conflict)
                    conflict = regular_bytes(*candidate);
            }
        }
    } catch (const std::exception&) {
        // Keep a readable primary available even on a read-only volume.
        unresolved = true;
    }
    for (bool backup : {false, true}) {
        if (backup && slot.game && !saving) {
            // Optional Load preview only. Never let a bad previous file
            // disable a good primary, or offer it as an Import source.
            if (reconcile && !unresolved) {
                try {
                    if (const auto bytes = regular_bytes(path.string() + ".previous")) {
                        auto game = decode_saved_game(*bytes);
                        check_compatible(game);
                        if (game.advance && adventures_enabled_)
                            game.advance->requires_adventures = true;
                        auto prior = std::make_shared<SaveSlot>();
                        prior->game = std::move(game);
                        prior->recovered = true;
                        prior->files.backup = sha256(*bytes);
                        slot.previous = std::move(prior);
                    }
                } catch (const std::exception&) {
                    // Save independently checks compatibility before writing.
                }
            }
            break;
        }
        const auto candidate = backup ? std::filesystem::path(path.string() + ".previous") : path;
        try {
            const auto status = std::filesystem::symlink_status(candidate);
            if (status.type() == std::filesystem::file_type::not_found)
                continue;
            if (!std::filesystem::is_regular_file(status))
                throw std::runtime_error("Expected a regular save file");
            auto bytes = read_file(candidate, 16384);
            if (saving || reconcile)
                (backup ? slot.files.backup : slot.files.primary) = sha256(bytes);
            auto game = decode_saved_game(bytes);
            check_compatible(game);
            if (saving && backup) {
                slot.files.backup_valid = true;
                slot.files.backup_cleared = game.advance && game.advance->game_cleared;
            }
            if (slot.game)
                break;
            // Upgrade an extras-only slot in memory. Loading never writes.
            if (game.advance && adventures_enabled_)
                game.advance->requires_adventures = true;
            slot.game = std::move(game);
            slot.recovered = backup;
            if (!backup && current)
                *current = std::move(bytes);
        } catch (const IncompatibleSave& e) {
            // An incompatible primary must never silently roll back.
            slot.issue = e.issue;
            slot.error = e.what();
            slot.write_blocked = true;
            break;
        } catch (const std::invalid_argument& e) {
            // A valid primary can still rotate into a damaged backup. A
            // damaged primary can be replaced only with a usable backup.
            if (!slot.game && slot.error.empty()) {
                slot.issue = SaveIssue::damaged;
                slot.error = e.what();
            }
        } catch (const std::system_error& e) {
            slot.issue = save_io_issue(e.code());
            slot.error = e.what();
            slot.write_blocked = true;
        } catch (const std::exception& e) {
            slot.issue = SaveIssue::unreadable;
            slot.error = e.what();
            slot.write_blocked = true;
        }
    }
    if (saving || slot.empty()) {
        try {
            if (const auto legacy = old_rollback(path)) {
                unresolved = true;
                if (slot.empty()) {
                    if (const auto bytes = regular_bytes(*legacy)) {
                        auto game = decode_saved_game(*bytes);
                        check_compatible(game);
                        if (game.advance && adventures_enabled_)
                            game.advance->requires_adventures = true;
                        slot.game = std::move(game);
                        slot.recovered = true;
                    }
                }
            }
        } catch (const std::exception&) {
            unresolved = true;
        }
    }
    if (conflict) {
        try {
            auto game = decode_saved_game(*conflict);
            check_compatible(game);
            if (game.advance && adventures_enabled_)
                game.advance->requires_adventures = true;
            auto recovery = std::make_shared<SaveSlot>();
            recovery->game = std::move(game);
            recovery->recovered = true;
            recovery->write_blocked = true;
            recovery->issue = SaveIssue::recovery;
            recovery->files.backup = sha256(*conflict);
            // Keep the ordinary Load/Extra choice. Only an explicit L/R
            // selection can substitute the rescued file for a usable save.
            if (slot.game)
                slot.previous = std::move(recovery);
            else if (slot.empty() || slot.issue == SaveIssue::damaged)
                slot = std::move(*recovery);
        } catch (const std::exception&) {
            // An incompatible or corrupt exchange still protects the slot.
        }
    }
    if (unresolved && (!slot.write_blocked || slot.issue == SaveIssue::recovery)) {
        slot.issue = SaveIssue::recovery;
        slot.error = "Check recovery files";
        slot.write_blocked = true;
    }
    if (!slot.game && !slot.error.empty())
        slot.write_blocked = true;
    return slot;
}
std::array<SaveSlot, 3> SaveStore::read() const {
    return {inspect_slot(0, false), inspect_slot(1, false), inspect_slot(2, false)};
}
std::array<SaveSlot, 3> SaveStore::save_destinations() const {
    return {inspect_slot(0, true), inspect_slot(1, true), inspect_slot(2, true)};
}
std::optional<unsigned> SaveStore::last_saved_slot() const {
    try {
        const auto path = folder_ / ".last-slot";
        if (std::filesystem::is_regular_file(std::filesystem::symlink_status(path))) {
            const auto value = read_file(path, 1);
            if (value.size() == 1 && value[0] >= '1' && value[0] <= '3')
                return static_cast<unsigned>(value[0] - '1');
        }
    } catch (const std::exception&) {
        // Optional cursor metadata cannot prevent access to a save.
    }
    return {};
}
SaveStore::WriteResult SaveStore::write(unsigned slot, const SavedGame& game,
                                        const SaveSlot* preview, SaveIntent intent) const {
    return publish_slot(slot, game, preview, false, intent);
}
std::array<SaveSlot, 3> SaveStore::import_sources() const {
    if (bank_ != SaveBank::advance)
        return {};
    const SaveStore original(folder_.parent_path());
    std::array<SaveSlot, 3> sources;
    for (unsigned i = 0; i < sources.size(); ++i) {
        sources[i] = original.inspect_slot(i, false, nullptr, false);
        if (sources[i].recovered)
            sources[i].game.reset();
    }
    return sources;
}
void SaveStore::import_vanilla(unsigned source_slot, unsigned destination_slot,
                               const SavedGame* preview) const {
    if (bank_ != SaveBank::advance)
        throw std::invalid_argument("Import requires an Advance destination");
    // Read exactly the chosen current file. Never silently substitute the
    // backup or modify the source directory, even when upgrading an old schema.
    const auto source = slot_path(folder_.parent_path(), source_slot);
    auto game = decode_saved_game(read_file(source, 16384));
    if (game.advance)
        throw IncompatibleSave("Only original saves can be imported");
    if (preview && encode_saved_game(*preview) != encode_saved_game(game))
        throw std::runtime_error("The original save changed. Review it before copying");
    game.advance.emplace().requires_adventures = adventures_enabled_;
    publish_slot(destination_slot, game, nullptr, true, SaveIntent::normal);
}
SaveStore::WriteResult SaveStore::publish_slot(unsigned slot, const SavedGame& game,
                                               const SaveSlot* preview, bool importing,
                                               SaveIntent intent) const {
    const auto path = slot_path(folder_, slot);
    check_compatible(game);
    const auto bytes = encode_saved_game(game);
    if (bank_ == SaveBank::advance && std::filesystem::is_symlink(folder_))
        throw std::system_error(std::make_error_code(std::errc::not_a_directory),
                                "Advance saves require a separate directory");
    std::filesystem::create_directories(folder_);
    // Concurrent app instances serialize publication; readers always observe a
    // complete old or new file. An invalid current file never replaces a good backup.
    File lock(::open((folder_ / ".save-lock").c_str(), O_CREAT | O_RDWR | O_NOFOLLOW, 0600));
    lock_bank(lock.fd);
    const Rotation rotation(path, slot, bank_);
    rotation.recover();
    Bytes previous;
    const auto destination = inspect_slot(slot, true, &previous, false);
    if (preview && preview->files != destination.files)
        throw SaveChanged{};
    if (destination.write_blocked)
        throw std::runtime_error(destination.error);
    if (importing && !destination.empty())
        throw std::runtime_error("Choose an empty Advance save slot");
    // A second instance may have filled an empty slot or replaced the
    // save the user confirmed. Compare the same migrated view as the menu.
    if (preview && (preview->write_blocked || preview->empty() != destination.empty() ||
                    preview->recovered != destination.recovered ||
                    (destination.game && (!preview->game ||
                        encode_saved_game(*preview->game) != encode_saved_game(*destination.game)))))
        throw std::runtime_error("The slot changed. Reopen the save menu");
    // Recheck other slots under the same lock. A retry or identical write
    // never displaces a valid backup, even if it is the last clear.
    const bool preserve_clear = preview && previous != bytes && destination.has_clear(true) &&
        !(game.advance && game.advance->game_cleared) && intent != SaveIntent::replace_last_clear;
    const auto verify_clear = [&] {
        if (!preserve_clear)
            return;
        const bool include_backup = !destination.cleared();
        for (unsigned i = 0; i < 3; ++i)
            if (i != slot && inspect_slot(i, include_backup, nullptr, false).has_clear(include_backup))
                return;
        throw SaveChanged{};
    };
    verify_clear();
    File directory(::open(folder_.c_str(), O_RDONLY));
    if (intent == SaveIntent::retry_flush && (!preview || previous != bytes))
        throw std::runtime_error("Uncertain save changed. Review slots");
    auto files = destination.files;
    if (intent != SaveIntent::retry_flush && previous == bytes && !files.backup_valid) {
        // Supply a missing or damaged backup, but never rotate away a good
        // generation just to duplicate the current one.
        const Path backup = path.string() + ".previous";
        StagedFile copy(backup, previous);
        check_file(path, files.primary);
        copy.install_checked(backup, files.backup);
        files.backup = files.primary;
        files.backup_valid = true;
        files.backup_cleared = destination.cleared();
    } else if (previous != bytes) {
        const auto next = sha256(bytes);
        StagedFile current(path, bytes);
        if (previous.empty()) {
            check_file(path.string() + ".previous", files.backup);
            verify_clear();
            current.install_checked(path, files.primary, verify_clear);
        } else {
            rotation.overwrite(current, previous, files, next,
                               preserve_clear && destination.files.backup_cleared, verify_clear);
            files.backup = files.primary;
            files.backup_valid = true;
            files.backup_cleared = destination.cleared();
        }
        files.primary = next;
    }
    if (::fsync(directory.fd) < 0 && errno != EINVAL)
        throw SaveUncertain(errno, std::generic_category(), "Flush save folder");
    // C3/151D remembers a successful save, not a load, a preview or an
    // import. Keep this per-bank hint outside the save format and optional.
    if (!importing) {
        try {
            const std::array value{static_cast<std::uint8_t>('1' + slot)};
            publish(folder_ / ".last-slot", value);
        } catch (const std::exception&) {
            // The game is already durable. Never report a failed save here.
        }
    }
    return files;
}
} // namespace ff6
