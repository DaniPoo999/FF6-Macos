#pragma once
#include "ff6/advance_progress.hpp"
#include "ff6/menu_canvas.hpp"
#include "ff6/menu_navigation.hpp"
#include <memory>

namespace ff6 {
struct AdvanceEntry;
unsigned advance_bestiary_count(const AdvanceEntry& entry, const AdvanceProgress& progress);
struct AdvanceBestiaryUpdate {
    bool close = false;
    std::optional<MenuSound> sound{};
};

// Both entry points own their progress and input mapping. The book owns the
// page order and cursor, never a borrowed reference to a save or content pack.
class AdvanceBestiary {
  public:
    explicit AdvanceBestiary(const ContentPack& pack);
    AdvanceBestiaryUpdate advance(Buttons pressed, Buttons repeating, AdvanceProgress& progress);
    RasterScene scene(const AdvanceProgress& progress, const MenuWindowAppearance& appearance = {},
                      Rgb555 font_color = 32767, std::uint8_t intensity = 15) const;
    ByteView title() const;
    std::size_t selection() const { return cursor_; }
    bool in_details() const { return page_ != Page::list; }

  private:
    struct Assets;
    std::shared_ptr<const Assets> assets_;
    enum class Page { list, stats, attributes };
    Page page_ = Page::list;
    std::size_t cursor_ = 0, scroll_ = 0;
};
} // namespace ff6
