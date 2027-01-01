#include "ff6/io.hpp"
#include "ff6/saved_game.hpp"
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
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
    void overwrite(const std::filesystem::path& path, const std::filesystem::path& backup,
                   ByteView previous) {
        StagedFile rotated(backup, previous);
        // Keep the older inode until both renames succeed. The temporary
        // link lives on the same volume and needs no copy of the save data.
        const auto rollback = rotated.name_ + ".rollback";
        const bool existed = ::link(backup.c_str(), rollback.c_str()) == 0;
        if (!existed && errno != ENOENT)
            fail("Protect previous save");
        try {
            rotated.install(backup);
        } catch (...) {
            if (existed)
                ::unlink(rollback.c_str());
            throw;
        }
        try {
            install(path);
        } catch (...) {
            // If restoration itself fails, leave the .rollback link intact.
            if ((existed ? ::rename(rollback.c_str(), backup.c_str()) : ::unlink(backup.c_str())) < 0)
                fail("Restore previous save");
            throw;
        }
        if (existed)
            ::unlink(rollback.c_str());
    }
};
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
SaveSlot SaveStore::inspect_slot(unsigned index, bool saving, Bytes* current) const {
    const auto path = slot_path(folder_, index);
    SaveSlot slot;
    for (bool backup : {false, true}) {
        // Load never depends on a backup when the current save is valid.
        // Save checks both files, including a backup it would rotate away.
        if (backup && slot.game && !saving)
            break;
        const auto candidate = backup ? std::filesystem::path(path.string() + ".previous") : path;
        try {
            const auto status = std::filesystem::symlink_status(candidate);
            if (status.type() == std::filesystem::file_type::not_found)
                continue;
            if (!std::filesystem::is_regular_file(status))
                throw std::runtime_error("Expected a regular save file");
            auto bytes = read_file(candidate, 16384);
            auto game = decode_saved_game(bytes);
            check_compatible(game);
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
void SaveStore::write(unsigned slot, const SavedGame& game, const SaveSlot* preview) const {
    publish_slot(slot, game, preview, false);
}
std::array<SaveSlot, 3> SaveStore::import_sources() const {
    if (bank_ != SaveBank::advance)
        return {};
    auto sources = SaveStore(folder_.parent_path()).read();
    for (auto& slot : sources)
        if (slot.recovered)
            slot.game.reset();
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
    publish_slot(destination_slot, game, nullptr, true);
}
void SaveStore::publish_slot(unsigned slot, const SavedGame& game, const SaveSlot* preview,
                             bool importing) const {
    const auto path = slot_path(folder_, slot);
    const auto backup = std::filesystem::path(path.string() + ".previous");
    check_compatible(game);
    const auto bytes = encode_saved_game(game);
    if (bank_ == SaveBank::advance && std::filesystem::is_symlink(folder_))
        throw std::system_error(std::make_error_code(std::errc::not_a_directory),
                                "Advance saves require a separate directory");
    std::filesystem::create_directories(folder_);
    // Concurrent app instances serialize publication; readers always observe a
    // complete old or new file. An invalid current file never replaces a good backup.
    File lock(::open((folder_ / ".save-lock").c_str(), O_CREAT | O_RDWR, 0600));
    // The game thread also pumps events. Never wait here for another window.
    if (::flock(lock.fd, LOCK_EX | LOCK_NB) < 0) {
        if (errno == EWOULDBLOCK)
            throw SaveBusy{};
        fail("Lock save folder");
    }
    Bytes previous;
    const auto destination = inspect_slot(slot, true, &previous);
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
    // Fail an inaccessible directory before rotating either file. Only a
    // failed directory flush after the rename has an uncertain outcome.
    File directory(::open(folder_.c_str(), O_RDONLY));
    StagedFile current(path, bytes);
    if (previous.empty())
        current.install(path);
    else
        current.overwrite(path, backup, previous);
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
}
} // namespace ff6
