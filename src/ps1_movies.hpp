#pragma once
#include <filesystem>
#include <functional>
#include <string>

namespace ff6 {
inline constexpr char movie_directory[] = "PlayStation";
inline constexpr char opening_movie[] = "Opening.mov";
inline constexpr char ending_movie[] = "Ending.mov";

struct DiscMovies {
    std::filesystem::path disc;
    bool opening = false;
    bool ending = false;
    bool enabled() const { return opening || ending; }
};
void build_disc_movies(const DiscMovies& selection, const std::filesystem::path& staging,
                       const std::filesystem::path& converter, const std::function<bool()>& cancelled,
                       const std::function<void(const std::string&)>& progress);
} // namespace ff6
