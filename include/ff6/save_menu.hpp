#pragma once
#include "ff6/advance_bestiary.hpp"
#include "ff6/advance_catalog.hpp"
#include "ff6/advance_tracks.hpp"
#include "ff6/menu_canvas.hpp"
#include "ff6/saved_game.hpp"
namespace ff6 {
enum class SaveMenuMode { save, load };
enum class SaveMenuPhase { slots, confirm, request, leaving, complete, extra, bestiary, player };
struct SaveMenuChoice {
    bool new_game = false;
    unsigned slot = 0;
    std::optional<unsigned> import_to{};
};
class SaveMenu {
  public:
    SaveMenu(const ContentPack& pack, SaveMenuMode mode, std::array<SaveSlot, 3> slots,
             MenuWindowAppearance appearance, InputSettings settings, Buttons held = 0,
             std::optional<unsigned> last_slot = {});
    std::vector<std::uint8_t> advance(Buttons buttons);
    RasterScene scene() const;
    // A zero song stops only the music group. Effects keep their owners.
    std::optional<AdvanceTrack> take_preview();
    unsigned selected_track() const { return track_; }
    SaveMenuPhase phase() const {
        return phase_;
    }
    SaveMenuMode mode() const {
        return mode_;
    }
    const std::optional<SaveMenuChoice>& choice() const {
        return choice_;
    }
    const SavedGame& selected_game() const {
        return active_slots().at(choice_.value().slot).game.value();
    }
    const std::string& notice() const {
        return notice_;
    }
    void saved(SavedGame&& game);
    void offer_clear_save();
    bool clearing() const { return clear_data_; }
    void offer_import(std::array<SaveSlot, 3> sources);
    void imported(std::array<SaveSlot, 3> slots);
    bool importing() const { return importing_; }
    void finish_request(std::string error = {});

  private:
    void load_extras(const ContentPack& pack);
    bool has_extras() const { return book_ || !tracks_.empty(); }
    bool music_unlocked() const;
    void next_book_slot(unsigned step);
    std::optional<MenuSound> advance_extras(Buttons press, Buttons repeat);
    RasterScene extras_scene() const;
    std::optional<AdvanceBestiary> book_;
    AdvanceCatalog tracks_;
    std::optional<AdvanceTrack> preview_;
    unsigned extra_ = 0, book_slot_ = 0, track_ = 0, top_ = 0;
    std::optional<unsigned> playing_;
    bool interrupted_ = false;
    MenuLayoutAssets assets_;
    SaveMenuMode mode_;
    std::array<SaveSlot, 3> slots_;
    std::optional<std::array<SaveSlot, 3>> sources_;
    bool importing_ = false, clear_data_ = false, has_advance_ = false;
    unsigned load_cursor_ = 0;
    const std::array<SaveSlot, 3>& active_slots() const { return importing_ ? sources_.value() : slots_; }
    MenuWindowAppearance appearance_;
    InputSettings settings_;
    InputState input_;
    SaveMenuPhase phase_ = SaveMenuPhase::slots;
    std::optional<SaveMenuChoice> choice_;
    std::string notice_;
    unsigned cursor_ = 0, answer_ = 0, invalid_ = 0;
    std::uint8_t intensity_ = 0;
    std::vector<std::array<Tile, 6>> actors_;
    std::array<std::array<Rgb555, 16>, 8> field_colors_{};
    void draw_actor(MenuCanvas&, const SavedGame&, unsigned id, bool selected, int x, int y) const;
    std::array<std::array<Rgb555, 16>, 23> actor_colors_{};
    std::array<Rgb555, 16> gray_{};
};
} // namespace ff6
