#include "ff6/optional_mods.hpp"
#include "ff6/advance.hpp"
#include "ff6/codecs.hpp"
#include "ff6/pixel_text.hpp"
#include "ff6/pixel_dash.hpp"
#include <algorithm>

namespace ff6 {
namespace {
constexpr std::size_t title_size = 13004;
constexpr std::string_view title_hash =
    "4a850338f0e94f82c615766036fe914138617f9655bb25519902a034c8f76d98";
}
bool has_japanese_title_mod(const ContentPack& pack) {
    return std::ranges::find(pack.resources, japanese_title_resource, &Resource::id) !=
           pack.resources.end();
}
ByteView pixel_opera(const ContentPack& pack) {
    const auto it = std::ranges::find(pack.resources, pixel_opera_resource, &Resource::id);
    return it == pack.resources.end() ? ByteView{} : ByteView{it->bytes};
}
bool has_pixel_diagonal(const ContentPack& pack) {
    const auto it = std::ranges::find(pack.resources, pixel_diagonal_resource, &Resource::id);
    if (it == pack.resources.end()) return false;
    if (it->bytes.size() != 2 || it->bytes[0] != 30 || it->bytes[1] != 15)
        throw std::runtime_error("Invalid Pixel Remaster direction sectors");
    return true;
}
PixelDash load_pixel_dash(const ContentPack& pack) {
    PixelDash result;
    const auto it = std::ranges::find(pack.resources, pixel_dash_resource, &Resource::id);
    if (it != pack.resources.end()) {
        if (it->bytes.size() != result.ticks.size() || hex(sha256(it->bytes)) !=
            "5f10dc00377411f3a00fcc5a49a6e1c777324dc36059cced935798b3a9504267")
            throw std::runtime_error("Invalid Pixel Remaster movement timings");
        std::ranges::copy(it->bytes, result.ticks.begin());
    }
    return result;
}
void verify_optional_mods(const ContentPack& pack) {
    const auto base_count = inventory().size();
    if (pack.resources.size() == base_count)
        return;
    // The ordered readers below enforce exact membership and reject extra
    // resources. Keep the Advance inventory in a single place.
    if (pack.resources.size() < base_count)
        throw std::runtime_error("Missing base game resources");
    const auto extra = std::span{pack.resources}.subspan(base_count);
    const auto first_advance = std::ranges::find_if(extra, [](const Resource& r) {
        return r.id.starts_with("mod_gba_");
    });
    verify_advance_resources({first_advance, extra.end()});
    auto end = base_count + static_cast<std::size_t>(first_advance - extra.begin());
    if (end > base_count && pack.resources[end - 1].id == pixel_diagonal_resource) {
        (void)has_pixel_diagonal(pack);
        --end;
    }
    if (end > base_count && pack.resources[end - 1].id == pixel_dash_resource) {
        (void)load_pixel_dash(pack);
        --end;
    }
    bool title = false, restoration = false, opera = false;
    for (std::size_t i = base_count; i < end; ++i) {
        const auto& resource = pack.resources[i];
        if (resource.id == japanese_title_resource && !title && !restoration && !opera) {
            if (resource.bytes.size() != title_size || hex(sha256(resource.bytes)) != title_hash)
                throw std::runtime_error("Invalid Japanese SNES title resource");
            title = true;
        } else if (resource.id == japanese_restoration_resource && !restoration && !opera) {
            verify_japanese_restoration(resource.bytes);
            restoration = true;
        } else if (resource.id == pixel_opera_resource && !opera) {
            opera = true;
            if (hex(sha256(resource.bytes)) !=
                "1c169c371d93d8e71e3b722bf9358e5fac779fabca14c05fa625798f24b63414")
                throw std::runtime_error("Invalid English Opera resource");
        } else if (resource.id == pixel_text_resource && i + 1 == end) {
            if (hex(sha256(resource.bytes)) !=
                "deb7e2935c9075d15f259e7c1dfdf51a8f8c806c9aa985c0a42567c110a8dae4")
                throw std::runtime_error("Invalid Pixel Remaster English text");
            verify_pixel_text(resource.bytes);
        } else {
            throw std::runtime_error("Unsupported, duplicate or unordered optional mod resource");
        }
    }
}
void add_japanese_title_mod(ContentPack& pack, Bytes source_rom) {
    verify_canonical(pack);
    if (has_japanese_title_mod(pack))
        throw std::runtime_error("Japanese title mod is already installed");
    if (source_rom.size() == rom_size + 512)
        source_rom.erase(source_rom.begin(), source_rom.begin() + 512);
    if (source_rom.size() != rom_size || hex(sha256(source_rom)) != japanese_snes_rom_hash)
        throw std::runtime_error(
            "Japanese title graphics require an unmodified Final Fantasy VI (Japan) SNES ROM "
            "(3 MiB, optionally with a 512-byte copier header).");

    // JP LoadTitleGfx and TitleState_04/05. Decode mixed code/data privately, then
    // retain only reviewed visual data and semantic operand values. No executable
    // regions or original callbacks enter the pack or the native runtime.
    const auto graphics = decompress_lzss(slice(source_rom, 0x18f000, 24214));
    const auto program = decompress_lzss(slice(source_rom, 0x2686c, 8678));
    Bytes data;
    append(data, slice(graphics, 0x7930, 0x3110));
    append(data, slice(program, 0x29fc, 78)); // Two sprite descriptor groups.
    append(data, slice(program, 0x2ae5, 320)); // Illustration + nine title palettes.
    append(data, slice(program, 0x23d1, 32)); // Illustration's initial palette.
    // Group origins, reveal height/extent and illustration fade period.
    for (const auto offset : {0x255U, 0x25aU, 0x288U, 0x28dU, 0x481U, 0x4a8U, 0x265U})
        data.push_back(slice(program, offset, 1)[0]);
    data.push_back(static_cast<std::uint8_t>(63U + read16(program, 0x282a) / 4U - 1U));
    data.push_back(static_cast<std::uint8_t>((read16(program, 0x2812) - 0x3d02U) / 4U));
    data.push_back(static_cast<std::uint8_t>(read16(program, 0x2819) / 4U));
    append(data, slice(program, 0x29e9, 2)); // Blank tile word.
    append(data, slice(program, 0x2964, 2)); // Logo tile adjustment.
    if (data.size() != title_size || hex(sha256(data)) != title_hash)
        throw std::runtime_error("Japanese title extraction recipe mismatch");
    pack.resources.insert(pack.resources.begin() + static_cast<std::ptrdiff_t>(inventory().size()),
                          {std::string(japanese_title_resource), std::move(data)});
}
} // namespace ff6
