#pragma once

#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <sys/types.h>

namespace builder {
inline constexpr char game_name[] = "Final Fantasy VI.app";
inline constexpr char notices_name[] = "FFVI Dependency Notices.txt";
using Features = std::set<std::string>;

struct Installation {
    dev_t device;
    ino_t inode;
    Features features;
    Features damaged_movies{};
    bool operator==(const Installation&) const = default;
};

// Identify an existing outer game without executing it or opening any saves.
Installation inspect(const std::filesystem::path& app);
void check_target(const std::filesystem::path& app, const Installation& expected);
bool needs_notices(const std::filesystem::path& folder, bool rebuilding,
                   const std::filesystem::path& bundled_notices);
void publish(const std::filesystem::path& staged, const std::filesystem::path& destination,
             const std::optional<Installation>& previous,
             const std::filesystem::path& bundled_notices = {});
} // namespace builder
