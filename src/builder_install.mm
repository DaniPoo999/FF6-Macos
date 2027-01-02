#include "builder_install.hpp"
#include "ff6/content.hpp"
#include "ff6/io.hpp"
#include "macos_game_bundle.hpp"
#include "movie_files.hpp"
#import <AppKit/AppKit.h>
#include <cerrno>
#include <stdio.h>
#include <sys/stat.h>

namespace builder {
namespace fs = std::filesystem;
namespace {
void require(bool ok) {
    if (!ok) throw std::runtime_error(
        "Choose an intact Final Fantasy VI.app created by FFVI Builder, or use a new folder.");
}

NSData* metadata(const fs::path& path) {
    require(fs::is_regular_file(fs::symlink_status(path)));
    auto bytes = ff6::read_file(path, 1024 * 1024);
    return [NSData dataWithBytes:bytes.data() length:bytes.size()];
}

bool missing(const fs::path& path) {
    return fs::symlink_status(path).type() == fs::file_type::not_found;
}

void rename_exclusive(const fs::path& from, const fs::path& to) {
    if (::renamex_np(from.c_str(), to.c_str(), RENAME_EXCL) != 0)
        throw std::system_error(errno, std::generic_category(), "Publishing " + to.filename().string());
}

bool same_file(const fs::path& path, const struct stat& expected) {
    struct stat actual{};
    return ::lstat(path.c_str(), &actual) == 0 &&
           actual.st_dev == expected.st_dev && actual.st_ino == expected.st_ino;
}

// Keep the old bundle outside the temporary directory's recursive cleanup.
// Never fall back to deleting an installation or doing a two-rename update.
void exchange(const fs::path& staged, const fs::path& destination, const Installation& previous) {
    NSDateFormatter* format = [[NSDateFormatter alloc] init];
    format.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
    format.dateFormat = @"yyyy-MM-dd HH.mm.ss";
    auto name = std::string("Previous FFVI Build ") + [format stringFromDate:NSDate.date].UTF8String;
    auto folder = destination.parent_path() / name;
    if (!fs::create_directory(folder)) {
        folder += " " + std::string(NSUUID.UUID.UUIDString.UTF8String);
        if (!fs::create_directory(folder))
            throw std::runtime_error("Could not reserve a backup folder.");
    }
    const auto backup = folder / destination.filename();
    try {
        struct stat replacement{};
        if (::lstat(staged.c_str(), &replacement) != 0)
            throw std::system_error(errno, std::generic_category(), "Checking completed game");
        rename_exclusive(staged, backup);
        try {
            check_target(destination, previous);
            if (::renamex_np(backup.c_str(), destination.c_str(), RENAME_SWAP) != 0)
                throw std::system_error(errno, std::generic_category(),
                                        "This folder could not exchange apps safely. Choose a new folder");
            // A second Builder can win the race between the check and exchange.
            struct stat displaced{};
            if (::lstat(backup.c_str(), &displaced) != 0 || displaced.st_dev != previous.device ||
                displaced.st_ino != previous.inode) {
                if (!same_file(destination, replacement) ||
                    ::renamex_np(backup.c_str(), destination.c_str(), RENAME_SWAP) != 0)
                    throw std::runtime_error("The destination changed during installation. Check both game folders.");
                throw std::runtime_error("Another installation finished first. Select the game again.");
            }
        } catch (...) {
            if (same_file(backup, replacement)) rename_exclusive(backup, staged);
            throw;
        }
    } catch (...) {
        std::error_code ignored;
        fs::remove(folder, ignored);
        throw;
    }
}
} // namespace

Installation inspect(const fs::path& app) {
    struct stat info{};
    require(::lstat(app.c_str(), &info) == 0 && S_ISDIR(info.st_mode));
    const auto contents = app / "Contents";
    const auto resources = contents / "Resources";
    for (const auto& dir : {contents, resources, contents / "MacOS"})
        require(fs::is_directory(fs::symlink_status(dir)));
    for (const auto& file : {contents / "MacOS/ff6-game", resources / "content.ff6pack"})
        require(fs::is_regular_file(fs::symlink_status(file)));
    id plist = [NSPropertyListSerialization propertyListWithData:metadata(contents / "Info.plist")
        options:NSPropertyListImmutable format:nil error:nil];
    require([plist isKindOfClass:NSDictionary.class] &&
            [plist[@"CFBundleIdentifier"] isEqual:@"org.ff6native.game"] &&
            [plist[@"CFBundleExecutable"] isEqual:@"ff6-game"]);
    id manifest = [NSJSONSerialization JSONObjectWithData:metadata(resources / "content-manifest.json")
        options:0 error:nil];
    require([manifest isKindOfClass:NSDictionary.class] && [manifest[@"schema"] isEqual:@1] &&
            [manifest[@"rom_sha256"] isEqual:[NSString stringWithUTF8String:ff6::rom_hash.data()]]);
    Installation result{info.st_dev, info.st_ino, {}};
    id mods = manifest[@"optional_mods"];
    require(!mods || [mods isKindOfClass:NSArray.class]);
    for (id mod in mods) {
        require([mod isKindOfClass:NSDictionary.class]);
        NSString* key = mod[@"id"];
        require([key isKindOfClass:NSString.class] && key.length &&
                key.length == std::string_view(key.UTF8String).size() &&
                result.features.emplace(key.UTF8String, key.length).second);
    }
    // Movies are external to the pack, including in builds made before 0.6.6.
    const auto clips = resources / ff6::movie_directory;
    namespace movies = ff6::movie_files;
    for (const auto& clip : {movies::opening, movies::ending}) {
        const auto state = movies::inspect(clips / clip.file, clip);
        if (state == movies::State::absent) continue;
        // Preserve the selection so rebuilding repairs a broken pair.
        result.features.insert(clip.file);
        if (state == movies::State::damaged) result.damaged_movies.insert(clip.file);
    }
    return result;
}

void check_target(const fs::path& app, const Installation& expected) {
    if (inspect(app) != expected)
        throw std::runtime_error("The installed game changed. Choose it again before rebuilding.");
    for (NSString* identifier in @[@"org.ff6native.game",
                                  [NSString stringWithUTF8String:macos_game::low_power_id]]) {
        for (NSRunningApplication* running in
             [NSRunningApplication runningApplicationsWithBundleIdentifier:identifier]) {
            NSURL* url = running.bundleURL;
            if (!url.fileSystemRepresentation) continue;
            std::error_code error;
            if (fs::equivalent(url.fileSystemRepresentation, app, error) ||
                fs::equivalent(url.fileSystemRepresentation, app / macos_game::low_power_app, error))
                throw std::runtime_error("Save and quit Final Fantasy VI before rebuilding it.");
        }
    }
}

bool needs_notices(const fs::path& folder, bool rebuilding, const fs::path& bundled_notices) {
    const auto notices = folder / notices_name;
    if (!fs::is_regular_file(bundled_notices))
        throw std::runtime_error("Missing dependency notices. Rebuild or reinstall FFVI Builder.");
    if (missing(notices)) return true;
    if (!rebuilding)
        throw std::runtime_error("FFVI Dependency Notices.txt already exists. Choose another folder.");
    if (!fs::is_regular_file(fs::symlink_status(notices)) ||
        ff6::read_file(notices, 256 * 1024) != ff6::read_file(bundled_notices, 256 * 1024))
        throw std::runtime_error("Dependency notices differ. Preserve them and choose a new folder.");
    return false;
}

void publish(const fs::path& staged, const fs::path& destination,
             const std::optional<Installation>& previous, const fs::path& bundled_notices) {
    const auto notices = destination.parent_path() / notices_name;
    const auto sidecar = staged.parent_path() / notices_name;
    struct stat identity{};
    bool added = false;
    if (!bundled_notices.empty()) {
        if (needs_notices(destination.parent_path(), previous.has_value(), bundled_notices)) {
            ff6::write_new_file(sidecar, ff6::read_file(bundled_notices, 256 * 1024));
            if (::lstat(sidecar.c_str(), &identity) != 0)
                throw std::system_error(errno, std::generic_category(), "Checking dependency notices");
            rename_exclusive(sidecar, notices);
            added = true;
        }
    }
    try {
        if (previous) exchange(staged, destination, *previous);
        else rename_exclusive(staged, destination);
    } catch (...) {
        if (added && same_file(notices, identity)) rename_exclusive(notices, sidecar);
        throw;
    }
}
} // namespace builder
