#include "ff6/switch_music_build.hpp"
#include "ff6/switch_package.hpp"
#include "ff6/pixel_music.hpp"
#include <algorithm>
#include <charconv>
#include <map>
#include <stdexcept>

namespace ff6 {
Bytes extract_switch_opera(SwitchMusicPackage& package);
namespace {
// Independently matched cross-version identities, not either game's table.
// The Opera false starts (44) play crowd noise, a sound effect in the
// Switch scene. Keep these native. The vocal tracks select the English banks.
struct Identity { std::uint8_t recording; unsigned catalog_id; };
constexpr Identity identities[]{
    // Switch catalog 73 is a silent placeholder. The audible title opening is
    // in combined catalog 105; native title restart/stop still bound playback.
    {1,69}, {2,105}, {3,1}, {4,2}, {5,4}, {6,27}, {7,12}, {8,49}, {9,19}, {10,8}, {11,28},
    {12,14}, {13,5}, {14,30}, {15,50}, {16,42}, {17,60}, {18,23},
    {19,29}, {20,25}, {21,43}, {22,9}, {23,3}, {24,16}, {25,18},
    {26,24}, {27,44}, {28,13}, {29,22}, {31,26}, {32,17}, {33,51},
    {34,41}, {35,10}, {36,6}, {38,37}, {39,92}, {40,20}, {41,31}, {42,21}, {43,47}, {45,59},
    {46,11}, {47,7}, {48,62}, {49,48}, {50,15}, {51,54}, {52,57},
    {53,46}, {54,53}, {55,61}, {56,74}, {61,32}, {62,55},
    {65,33}, {66,85}, {67,35}, {68,38}, {69,99}, {70,40}, {71,45}, {75,52},
    // The world and Narshe scripts play 83. Its quiet lead-in leaves
    // room for the wind, unlike the immediate album opening (56).
    {76,58}, {77,63}, {78,64}, {79,83},
    // Separate looping tower sections, finite descent, looping battle and
    // the two cinematic recordings. The album versions cannot follow play.
    {59,65}, {tower_continuations[0],66}, {tower_continuations[1],67},
    {82,68}, {80,70}, {83,71}, {84,72}
};
struct CatalogEntry { std::string bundle, asset; };
bool component(std::string_view value) {
    return !value.empty() && value.size() < 128 &&
        std::all_of(value.begin(), value.end(), [](unsigned char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                   (c >= '0' && c <= '9') || c == '_' || c == '.';
        }) && value.find("..") == std::string_view::npos;
}
std::map<unsigned, CatalogEntry> catalog(ByteView bundle) {
    auto assets = extract_unity_text_assets(bundle);
    const auto item = std::find_if(assets.begin(), assets.end(), [](const auto& a) {
        return a.name == "bgm_asset";
    });
    if (item == assets.end() || item->data.size() > 1024U * 1024U)
        throw std::runtime_error("Switch music catalog is missing or unsupported");
    std::string_view text(reinterpret_cast<const char*>(item->data.data()), item->data.size());
    if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
    std::map<unsigned, CatalogEntry> result;
    bool header = true;
    while (!text.empty()) {
        const auto end = text.find('\n');
        auto line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (header) {
            if (line != "id,bgm_name,asset_name")
                throw std::runtime_error("Unsupported Switch music catalog columns");
            header = false;
            continue;
        }
        if (line.empty()) continue;
        const auto first = line.find(','), second = line.find(',', first + 1);
        unsigned id = 0;
        if (first == std::string_view::npos || second == std::string_view::npos)
            throw std::runtime_error("Malformed Switch music catalog row");
        const auto parsed = std::from_chars(line.data(), line.data() + first, id);
        auto bundle_name = line.substr(first + 1, second - first - 1);
        auto asset_name = line.substr(second + 1);
        if (parsed.ec != std::errc{} || parsed.ptr != line.data() + first || id == 0 ||
            id > 1024 || !component(bundle_name) || !component(asset_name) ||
            !asset_name.ends_with(".mab"))
            throw std::runtime_error("Invalid Switch music catalog identity");
        CatalogEntry entry{std::string(bundle_name) + "_assets_all.bundle",
                           std::string(asset_name.substr(0, asset_name.size() - 4)) + ".nx.mab"};
        if (!result.emplace(id, std::move(entry)).second)
            throw std::runtime_error("Duplicate Switch music catalog identity");
    }
    return result;
}
Bytes music_bank(SwitchMusicPackage& package, const CatalogEntry& entry) {
    const auto bundles = package.music_bundles();
    const auto found = std::find_if(bundles.begin(), bundles.end(), [&](const auto& b) {
        return std::filesystem::path(b.path).filename() == entry.bundle;
    });
    if (found == bundles.end()) throw std::runtime_error("Required Switch music bundle is missing");
    auto assets = extract_unity_text_assets(package.read_music_bundle(found->path));
    const auto asset = std::find_if(assets.begin(), assets.end(), [&](const auto& a) {
        return a.name == entry.asset;
    });
    if (asset == assets.end()) throw std::runtime_error("Required arranged music bank is missing");
    return std::move(asset->data);
}
}
void SwitchMusicBuildOptions::validate() const {
    if (enabled() && (nsp.empty() || keys.empty()))
        throw std::runtime_error("Pixel Remaster music requires your base NSP and prod.keys");
}
Bytes build_switch_music(const SwitchMusicBuildOptions& options,
                        const std::filesystem::path& destination,
                        const std::filesystem::path& converter,
                        const std::function<bool()>& cancelled,
                        const std::function<void(const std::string&)>& progress) {
    options.validate();
    if (!options.enabled()) return {};
    const auto checkpoint = [&] {
        if (cancelled && cancelled()) throw std::runtime_error("Build cancelled");
    };
    checkpoint();
    progress("Verifying Switch music package…");
    SwitchMusicPackage package(options.nsp, options.keys, checkpoint);
    progress("Reading English Opera lyrics and performance timing…");
    auto opera = extract_switch_opera(package);
    const auto entries = catalog(package.read_music_catalog_bundle());
    // Infer this bank's non-secret obfuscation bytes from its own frame markers;
    // CRC validation rejects a wrong inference. Never embed the game's table.
    auto wrapper = derive_pixel_music_xor_key(music_bank(package, entries.at(7)));
    if (!std::filesystem::create_directory(destination))
        throw std::runtime_error("Music staging folder must not already exist");
    std::vector<PixelMusicEntry> index;
    for (const auto identity : identities) {
        checkpoint();
        progress("Converting arranged music " + std::to_string(index.size() + 1) + "/" +
                 std::to_string(std::size(identities)) + "…");
        const auto bank = music_bank(package, entries.at(identity.catalog_id));
        const auto output = destination / pixel_music_filename(identity.recording, false);
        const auto file = convert_pixel_music_track(bank, converter, output, cancelled, wrapper);
        index.push_back({identity.recording, false, file});
    }
    checkpoint();
    write_pixel_music_index(destination, index);
    return opera;
}
} // namespace ff6
