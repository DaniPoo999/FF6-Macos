#pragma once
#include "ff6/advance_bestiary.hpp"
#include "ff6/advance_catalog.hpp"
#include "ff6/advance_tracks.hpp"
#include "ff6/menu_canvas.hpp"
#include "ff6/saved_game.hpp"
namespace ff6 {
enum class SaveMenuMode { save, load };
enum class SaveMenuPhase { slots, confirm, request, leaving, complete, extra, bestiary, player, confirm_skip };
struct SaveMenuChoice {
    bool new_game = false;
    unsigned slot = 0;
    std::optional<unsigned> import_to{};
};
class SaveMenu {
  public:
    SaveMenu(const ContentPack& pack, SaveMenuMode mode, std::array<SaveSlot, 3> slots,
             MenuWindowAppearance appearance, InputSettings settings, Buttons held = 0,
             std::optional<unsigned> last_slot = {}, bool saving_cleared = false);
    std::vector<std::uint8_t> advance(Buttons buttons, const SaveStore* store = nullptr);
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
    const SaveSlot& selected_slot() const { return displayed_slot(choice_.value().slot); }
    const SavedGame& selected_game() const { return selected_slot().game.value(); }
    const std::string& notice() const {
        return notice_;
    }
    std::string_view hint() const { return hint_; }
    void write_selected(const SaveStore& store, SavedGame& game);
    void saved(SavedGame&& game);
    void request_failed(const SaveStore* store, const std::exception& error);
    void writer_busy();
    void offer_clear_save();
    bool clearing() const { return clear_data_; }
    void offer_import(std::array<SaveSlot, 3> sources);
    void imported(std::array<SaveSlot, 3> slots);
    bool importing() const { return importing_; }
    void finish_request();

  private:
    void load_extras(const ContentPack& pack);
    bool has_extras() const { return book_ || !tracks_.empty(); }
    bool music_unlocked() const;
    void next_book_slot(unsigned step);
    AdvanceProgress book_progress() const;
    std::optional<MenuSound> advance_extras(Buttons press, Buttons repeat, const SaveStore* store);
    RasterScene extras_scene() const;
    std::optional<AdvanceBestiary> book_;
    // Title browsing must not change the preview that Load will compare or restore.
    std::array<std::bitset<AdvanceProgress::bestiary_capacity>, 3> viewed_{};
    AdvanceCatalog tracks_;
    std::optional<AdvanceTrack> preview_;
    unsigned extra_ = 0, book_slot_ = 0, track_ = 0, top_ = 0;
    std::optional<unsigned> playing_;
    bool interrupted_ = false;
    MenuLayoutAssets assets_;
    SaveMenuMode mode_;
    std::array<SaveSlot, 3> slots_;
    std::optional<std::array<SaveSlot, 3>> sources_;
    bool importing_ = false, clear_data_ = false;
    bool browsing_backup_ = false;
    bool saving_cleared_ = false;
    bool replacing_last_clear() const;
    // Only the open Save screen can retry one of its own uncertain snapshots.
    std::array<std::optional<Digest>, 3> uncertain_{};
    unsigned load_cursor_ = 0, initial_load_cursor_ = 0;
    unsigned preferred_load_cursor(std::optional<unsigned> last_slot) const;
    bool refresh_selection(const SaveStore& store);
    void replace_load_slots(std::array<SaveSlot, 3>&& slots);
    bool refresh_load(const SaveStore& store, bool check_selection);
    void reject_selection(std::string_view hint);
    void update_notice();
    const std::array<SaveSlot, 3>& active_slots() const { return importing_ ? sources_.value() : slots_; }
    const SaveSlot& displayed_slot(unsigned index) const;
    MenuWindowAppearance appearance_;
    InputSettings settings_;
    InputState input_;
    SaveMenuPhase phase_ = SaveMenuPhase::slots;
    std::optional<SaveMenuChoice> choice_;
    std::string notice_;
    std::string_view hint_;
    unsigned cursor_ = 0, answer_ = 0, invalid_ = 0;
    std::uint8_t intensity_ = 0;
    std::vector<std::array<Tile, 6>> actors_;
    std::array<std::array<Rgb555, 16>, 8> field_colors_{};
    void draw_actor(MenuCanvas&, const SavedGame&, unsigned id, bool selected, int x, int y) const;
    std::array<std::array<Rgb555, 16>, 23> actor_colors_{};
    std::array<Rgb555, 16> gray_{};
};
} // namespace ff6
