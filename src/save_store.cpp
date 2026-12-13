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
void publish(const std::filesystem::path& destination, ByteView bytes) {
    auto name = destination.string() + ".tmp-XXXXXX";
    File file(::mkstemp(name.data()));
    try {
        std::size_t offset = 0;
        while (offset < bytes.size()) {
            const auto count = ::write(file.fd, bytes.data() + offset, bytes.size() - offset);
            if (count < 0 && errno == EINTR)
                continue;
            if (count < 0)
                fail("Write save file");
            if (count == 0)
                throw std::runtime_error("Save write made no progress");
            offset += static_cast<std::size_t>(count);
        }
        if (::fsync(file.fd) < 0)
            fail("Flush save file");
        if (::rename(name.c_str(), destination.c_str()) < 0)
            fail("Publish save file");
    } catch (...) {
        ::unlink(name.c_str());
        throw;
    }
}
} // namespace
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
        throw IncompatibleSave("This save requires Advance adventures");
}
std::array<SaveSlot, 3> SaveStore::read() const {
    std::array<SaveSlot, 3> result;
    for (unsigned i = 0; i < 3; ++i) {
        const auto path = slot_path(folder_, i);
        auto& slot = result[i];
        for (unsigned version = 0; version < 2; ++version) {
            const auto candidate =
                version ? std::filesystem::path(path.string() + ".previous") : path;
            try {
                if (!std::filesystem::exists(candidate))
                    continue;
                auto game = decode_saved_game(read_file(candidate, 16384));
                check_compatible(game);
                // Upgrade an extras-only slot in memory. Loading never writes.
                if (game.advance && adventures_enabled_)
                    game.advance->requires_adventures = true;
                slot.game = std::move(game);
                slot.recovered = version != 0;
                break;
            } catch (const IncompatibleSave& e) {
                slot.error = e.what();
                break;
            } catch (const std::exception& e) {
                if (slot.error.empty())
                    slot.error = e.what();
            }
        }
    }
    return result;
}
std::optional<Bytes> SaveStore::checked_previous(const std::filesystem::path& path) const {
    if (!std::filesystem::exists(path)) return {};
    auto bytes = read_file(path, 16384);
    try {
        check_compatible(decode_saved_game(bytes));
    } catch (const IncompatibleSave&) {
        throw;
    } catch (const std::invalid_argument&) {
        // A corrupt file is replaceable but cannot be used for recovery.
        return {};
    }
    return bytes;
}
std::array<SaveSlot, 3> SaveStore::save_destinations() const {
    auto slots = read();
    for (unsigned i = 0; i < slots.size(); ++i) {
        auto& slot = slots[i];
        const auto path = slot_path(folder_, i);
        try {
            // Loading a valid primary never depends on the state of its backup.
            // Saving must protect both, even if the primary is recoverable.
            if (!slot.game || slot.recovered) checked_previous(path);
            if (!slot.recovered) checked_previous(path.string() + ".previous");
        } catch (const std::exception& e) {
            slot.write_blocked = true;
            slot.error = std::string("Protected slot. ") + e.what();
        }
    }
    return slots;
}
void SaveStore::write(unsigned slot, const SavedGame& game) const {
    publish_slot(slot, game, false);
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
        throw std::runtime_error("The original save changed. Reopen the load menu");
    game.advance.emplace().requires_adventures = adventures_enabled_;
    publish_slot(destination_slot, game, true);
}
void SaveStore::publish_slot(unsigned slot, const SavedGame& game, bool empty_only) const {
    const auto path = slot_path(folder_, slot);
    const auto backup = std::filesystem::path(path.string() + ".previous");
    check_compatible(game);
    const auto bytes = encode_saved_game(game);
    if (bank_ == SaveBank::advance && std::filesystem::is_symlink(folder_))
        throw std::runtime_error("Advance saves require a separate directory");
    std::filesystem::create_directories(folder_);
    // Concurrent app instances serialize publication; readers always observe a
    // complete old or new file. An invalid current file never replaces a good backup.
    File lock(::open((folder_ / ".save-lock").c_str(), O_CREAT | O_RDWR, 0600));
    if (::flock(lock.fd, LOCK_EX) < 0)
        fail("Lock save folder");
    if (empty_only && (std::filesystem::exists(std::filesystem::symlink_status(path)) ||
                       std::filesystem::exists(std::filesystem::symlink_status(backup))))
        throw std::runtime_error("Choose an empty Advance save slot");
    // Recheck both destinations under the writer lock. The user could have
    // changed builds or another instance could have saved since the slot list.
    const auto previous = checked_previous(path);
    checked_previous(backup);
    if (previous)
        publish(backup, *previous);
    publish(path, bytes);
    File directory(::open(folder_.c_str(), O_RDONLY));
    if (::fsync(directory.fd) < 0 && errno != EINVAL)
        fail("Flush save folder");
}
} // namespace ff6
