#include "ff6/save_menu.hpp"
#include "ff6/field_sprites.hpp"
#include "ff6/fit_text.hpp"
#include "ff6/party_menu.hpp"
#include "rom-materials/save_menu_text_columns.macros.inc"
#include "rom-materials/save_menu_text_rows.macros.inc"
#include "rom-materials/save_menu_name_columns.macros.inc"
#include "rom-materials/save_menu_row_step.macros.inc"
#include "rom-materials/save_menu_actor_x.macros.inc"
#include "rom-materials/save_menu_slot_cursor.macros.inc"
#include "rom-materials/save_menu_confirm_cursor.macros.inc"
#include "rom-materials/save_menu_confirm_step.macros.inc"
#include "rom-materials/save_menu_gray_palette_offset.macros.inc"
#include "rom-materials/party_actor_graphics_alias.macros.inc"
#include "rom-materials/party_label_palette.macros.inc"
#include "rom-materials/menu_navigation_sound_choices.macros.inc"
#include "rom-materials/menu_navigation_sound_bound.macros.inc"
#include "rom-materials/save_menu_actor_y_difference.macros.inc"
#include "rom-materials/save_menu_load_cursor_bias.macros.inc"
#include "rom-materials/save_confirm_clip_column.macros.inc"
#include "rom-materials/save_confirm_clip_row.macros.inc"
#include <algorithm>
namespace ff6 {
// C3/171D..188D and C3/197F provide the primary row, repeated slot
// spacing and actor anchors. The full source proof checks every repeated slot,
// matching name/level rows, matching HP rows and all actor frame offsets.
// Emit only independently compiled values; derive folded relative coordinates.
static_assert(FF6_ROM_VALUE_SAVE_MENU_TEXT_ROWS_0 == FF6_ROM_VALUE_SAVE_MENU_TEXT_ROWS_1);
static_assert(FF6_ROM_VALUE_SAVE_MENU_LOAD_CURSOR_BIAS_0 ==
              FF6_ROM_VALUE_SAVE_MENU_SLOT_CURSOR_2 - FF6_ROM_VALUE_SAVE_MENU_ROW_STEP_0);
namespace {
Bytes interface_text(std::string_view text) {
    Bytes out;
    for (char c : text)
        out.push_back(c == ' '               ? 255
                      : c >= 'A' && c <= 'Z' ? static_cast<std::uint8_t>(128 + c - 'A')
                      : c >= 'a' && c <= 'z' ? static_cast<std::uint8_t>(154 + c - 'a')
                                             : 255);
    return out;
}
std::string_view unavailable_label(const SaveSlot& slot) {
    if (slot.recovered)
        return "Backup only";
    switch (slot.issue) {
    case SaveIssue::damaged: return "Damaged save";
    case SaveIssue::newer: return "Needs a newer version";
    case SaveIssue::adventures: return "Needs Advance adventures";
    case SaveIssue::revision: return "Different game revision";
    case SaveIssue::incompatible: return "Incompatible save";
    case SaveIssue::permission: return "Access denied";
    case SaveIssue::folder: return "Folder unavailable";
    case SaveIssue::recovery: return "Check recovery files";
    default: return "Cannot read save";
    }
}
// One line in the existing save window. Do not expose paths or rely on
// localized operating system error strings to decide what to tell the player.
std::string_view io_hint(SaveIssue issue) {
    switch (issue) {
    case SaveIssue::permission: return "Check folder permissions";
    case SaveIssue::read_only: return "Use a writable save folder";
    case SaveIssue::no_space: return "Disk full. Free up space";
    case SaveIssue::folder: return "Check the save folder";
    case SaveIssue::recovery: return "Check recovery files";
    default: return {};
    }
}
std::optional<unsigned> first_loadable(const std::array<SaveSlot, 3>& slots) {
    for (unsigned i = 0; i < slots.size(); ++i)
        if (slots[i].game)
            return i;
    return {};
}
bool same_row(const SaveSlot& shown, const SaveSlot& current) {
    if (shown.recovered != current.recovered || shown.issue != current.issue ||
        shown.write_blocked != current.write_blocked || shown.empty() != current.empty())
        return false;
    if (!shown.game || !current.game)
        return !shown.game && !current.game;
    // Compare the entire migrated save, including progress absent from the preview.
    return encode_saved_game(*shown.game) == encode_saved_game(*current.game);
}
} // namespace
SaveMenu::SaveMenu(const ContentPack& pack, SaveMenuMode mode, std::array<SaveSlot, 3> slots,
                   MenuWindowAppearance appearance, InputSettings settings, Buttons held,
                   std::optional<unsigned> last_slot, bool saving_cleared)
    : assets_(load_menu_layouts(pack)), mode_(mode), slots_(std::move(slots)),
      appearance_(appearance), settings_(settings) {
    input_.previous = held;
    saving_cleared_ = saving_cleared;
    load_extras(pack);
    const auto sprites = load_field_sprites(pack);
    const auto metadata = pack.get("data_cff450_ending_animation");
    const auto animation = pack.get("data_d8e8c8_menu_animation_and_letters");
    const auto palettes = pack.get("interface_palettes_battle_char_pal_pal");
    const auto gray = pack.get("interface_palettes_menu_pal_pal").subspan(FF6_ROM_VALUE_SAVE_MENU_GRAY_PALETTE_OFFSET_0, 32);
    for (unsigned c = 0; c < 16; ++c)
        gray_[c] = read16(gray, c * 2) & 32767U;
    actors_.resize(sprites.graphics.size());
    const auto standing = sprites.selection.standing[static_cast<unsigned>(FieldFacing::down)];
    for (auto i = actor_colors_.size(); i < actors_.size(); ++i)
        actors_[i] = sprites.pose(static_cast<std::uint8_t>(i), standing);
    std::copy_n(sprites.palettes.begin(), field_colors_.size(), field_colors_.begin());
    for (unsigned i = 0; i < actor_colors_.size(); ++i) {
        const auto anim = read16(animation, 0x4f + i * 2) - 0xe8c8U;
        const auto frame = read16(animation, anim) - 0xe8c8U;
        if (slice(animation, frame, 9)[0] != 2)
            throw std::invalid_argument("Invalid save character drawing");
        const auto palette = ((animation[frame + 4] >> 1) & 7U) - 2;
        if (palette >= 6)
            throw std::invalid_argument("Invalid save character palette");
        for (unsigned c = 0; c < 16; ++c)
            actor_colors_[i][c] = read16(palettes, palette * 32 + c * 2) & 32767U;
        if (i == 22)
            continue; // Brown soldier shares character 14's image.
        for (unsigned row = 0; row < 3; ++row) {
            const unsigned offset = read16(metadata, 0x48f + row * 2);
            if (offset % 32)
                throw std::invalid_argument("Invalid menu character pose");
            for (unsigned col = 0; col < 2; ++col)
                actors_[i][row * 2 + col] =
                    sprites.tiles.at(sprites.graphics[i] + offset / 32 + col);
        }
    }
    if (mode_ == SaveMenuMode::load)
        cursor_ = preferred_load_cursor(last_slot);
    else if (last_slot && *last_slot < slots_.size() && slots_[*last_slot].game)
        cursor_ = *last_slot;
    initial_load_cursor_ = cursor_;
    update_notice();
}
unsigned SaveMenu::preferred_load_cursor(std::optional<unsigned> last_slot) const {
    if (last_slot && *last_slot < slots_.size() && slots_[*last_slot].game)
        return *last_slot + 1;
    if (const auto first = first_loadable(slots_))
        return *first + 1;
    return 0; // New Game
}
const SaveSlot& SaveMenu::displayed_slot(unsigned index) const {
    const auto& slot = active_slots().at(index);
    if (browsing_backup_ && index + 1 == cursor_ && slot.previous)
        return *slot.previous;
    return slot;
}
void SaveMenu::update_notice() {
    notice_.clear();
    hint_ = {};
    const bool load = mode_ == SaveMenuMode::load && !importing_;
    if (load && !cursor_)
        return;
    const auto& slot = displayed_slot(cursor_ - (load ? 1U : 0U));
    if (slot.previous && slot.previous->issue == SaveIssue::recovery)
        hint_ = load ? "L/R for recovery copy" : "Protected. Recover in Load";
    else if (slot.issue == SaveIssue::recovery && slot.recovered && slot.files.backup)
        hint_ = load ? "Recovery. Save elsewhere" : "Protected. Recover in Load";
    if (!hint_.empty()) {
        notice_ = hint_;
        return;
    }
    if (slot.write_blocked && !io_hint(slot.issue).empty()) {
        hint_ = io_hint(slot.issue);
    } else if (mode_ == SaveMenuMode::save && slot.write_blocked) {
        hint_ = "Protected. Pick another slot";
    } else if (load && browsing_backup_) {
        hint_ = "Backup   L/R for current";
    } else if (load && slot.previous) {
        hint_ = "Current   L/R for backup";
    } else if (slot.recovered) {
        hint_ = importing_ ? "Import needs a current save" : "Recovered previous save";
    } else if (!slot.game && !slot.empty()) {
        hint_ = "Choose another slot";
    }
    if (!hint_.empty())
        notice_ = hint_;
}
void SaveMenu::offer_clear_save() {
    if (mode_ != SaveMenuMode::save || phase_ != SaveMenuPhase::slots)
        throw std::logic_error("Clear data requires a new save screen");
    clear_data_ = true;
    const auto empty = std::ranges::find_if(slots_, &SaveSlot::empty);
    if (empty != slots_.end()) {
        cursor_ = static_cast<unsigned>(empty - slots_.begin());
        update_notice();
    }
}
void SaveMenu::offer_import(std::array<SaveSlot, 3> sources) {
    if (mode_ != SaveMenuMode::load || importing_)
        throw std::logic_error("Import is only available when loading");
    if (first_loadable(sources))
        sources_ = std::move(sources);
    else
        sources_.reset();
}
void SaveMenu::reject_selection(std::string_view hint) {
    phase_ = SaveMenuPhase::slots;
    choice_.reset();
    invalid_ = 8;
    hint_ = hint;
    notice_ = hint_;
}

void SaveMenu::writer_busy() {
    // Keep the preview while the writer is active. The next selection reads
    // the files again and still requires confirmation for an occupied slot.
    reject_selection("Save folder busy. Try again");
}

bool SaveMenu::replacing_last_clear() const {
    if (mode_ != SaveMenuMode::save || clear_data_ || saving_cleared_)
        return false;
    const auto& target = slots_[cursor_];
    if (!target.has_clear(true) || (uncertain_[cursor_] && !target.recovered &&
                                  uncertain_[cursor_] == target.files.primary))
        return false;
    const bool include_backup = !target.cleared();
    return std::ranges::count_if(slots_, [include_backup](const SaveSlot& slot) {
        return slot.has_clear(include_backup);
    }) == 1;
}

void SaveMenu::write_selected(const SaveStore& store, SavedGame& game) {
    const unsigned slot = choice_.value().slot;
    auto& shown = slots_.at(slot);
    auto& pending = uncertain_[slot];
    if (pending && shown.game && !shown.recovered && pending == shown.files.primary) {
        // The live clock has moved on. Restart and saved time must match
        // the first publication, even after several failed flush attempts.
        game = *shown.game;
        shown.files = store.write(slot, game, &shown, SaveIntent::retry_flush);
    } else {
        pending.reset();
        try {
            const auto intent = replacing_last_clear() ? SaveIntent::replace_last_clear
                                                        : SaveIntent::normal;
            shown.files = store.write(slot, game, &shown, intent);
        } catch (const SaveUncertain&) {
            pending = sha256(encode_saved_game(game));
            throw;
        }
    }
    // Saving elsewhere also commits this save count. A subsequent choice
    // is a new write, even if a different slot still has the same bytes.
    uncertain_ = {};
}

bool SaveMenu::refresh_selection(const SaveStore& store) {
    if (mode_ == SaveMenuMode::load)
        return refresh_load(store, true);

    // Save and clear data share this check, including rows previously
    // protected. A newly vacant slot must never consume the old Yes.
    auto latest = store.save_destinations();
    bool changed = !same_row(slots_[cursor_], latest[cursor_]);
    changed = changed || slots_[cursor_].files != latest[cursor_].files;
    // A temporary permission or backup problem can change the row without
    // changing the published bytes. Keep the retry until write_selected
    // compares it with the freshly confirmed game and the store rechecks it.
    const bool warned = replacing_last_clear();
    slots_ = std::move(latest);
    if (choice_ && warned != replacing_last_clear())
        changed = true;
    if (changed) {
        reject_selection("Slot changed. Review slots");
        return false;
    }
    update_notice();
    return true;
}

void SaveMenu::replace_load_slots(std::array<SaveSlot, 3>&& slots) {
    for (unsigned i = 0; i < slots.size(); ++i)
        if (viewed_[i].any() && !same_row(slots_[i], slots[i]))
            viewed_[i].reset();
    slots_ = std::move(slots);
}

bool SaveMenu::refresh_load(const SaveStore& store, bool check_selection) {
    auto latest = store.read();
    auto sources = store.import_sources();
    bool changed = false;
    if (check_selection && (importing_ || cursor_)) {
        const unsigned row = importing_ ? cursor_ : cursor_ - 1;
        changed = !same_row(active_slots()[row], importing_ ? sources[row] : latest[row]);
        // The current slot remains authoritative for Extra and Import.
        // A backup selection is valid only for the pair the player saw.
        if (browsing_backup_) {
            const auto& shown = slots_[row];
            const auto& next = latest[row];
            changed = changed || !shown.previous || !next.previous ||
                      shown.files.primary != next.files.primary ||
                      shown.previous->issue != next.previous->issue ||
                      shown.previous->files.backup != next.previous->files.backup;
        }
    }
    if (!check_selection || changed)
        browsing_backup_ = false;
    const bool occupied = check_selection && choice_ && choice_->import_to &&
                          !latest[*choice_->import_to].empty();
    replace_load_slots(std::move(latest));
    initial_load_cursor_ = preferred_load_cursor(store.last_saved_slot());
    auto& load_cursor = importing_ ? load_cursor_ : cursor_;
    if (load_cursor && !slots_[load_cursor - 1].game && (importing_ || changed || !check_selection))
        load_cursor = initial_load_cursor_;

    if (importing_) {
        const auto first = first_loadable(sources);
        if (!first) {
            sources_.reset();
            importing_ = false;
            cursor_ = load_cursor_;
            reject_selection("No original saves to copy");
            return false;
        }
        if (!sources[cursor_].game && (changed || !check_selection))
            cursor_ = *first;
        sources_ = std::move(sources);
    } else
        offer_import(std::move(sources));
    if (changed || occupied) {
        reject_selection(occupied ? "Slot taken. Choose again" : "Save changed. Review slots");
        return false;
    }
    update_notice();
    return true;
}

void SaveMenu::imported(std::array<SaveSlot, 3> slots) {
    if (!importing_ || phase_ != SaveMenuPhase::request || !choice_ || !choice_->import_to)
        throw std::logic_error("No import requested");
    replace_load_slots(std::move(slots));
    cursor_ = *choice_->import_to + 1;
    if (!initial_load_cursor_)
        initial_load_cursor_ = cursor_;
    importing_ = false;
    choice_.reset();
    phase_ = SaveMenuPhase::slots;
    update_notice();
}
std::vector<std::uint8_t> SaveMenu::advance(Buttons buttons, const SaveStore* store) {
    sample_input(input_, settings_, InputContext::menu, buttons, 0);
    std::vector<std::uint8_t> sounds;
    if (invalid_)
        --invalid_;
    if (phase_ == SaveMenuPhase::leaving) {
        intensity_ = static_cast<std::uint8_t>(intensity_ >= 2 ? intensity_ - 2 : 0);
        if (!intensity_)
            phase_ = SaveMenuPhase::complete;
        return sounds;
    }
    if (phase_ == SaveMenuPhase::complete || phase_ == SaveMenuPhase::request)
        return sounds;
    if (intensity_ < 15) {
        intensity_ = static_cast<std::uint8_t>(std::min(15U, unsigned{intensity_} + 2));
        return sounds;
    }
    const auto press = input_.pressed, repeat = input_.repeating;
    if (phase_ == SaveMenuPhase::confirm_skip) {
        // A held direction or a simultaneous A must not select and confirm
        // the irreversible choice. B always returns to the pending save.
        if (held(press, Button::b) || (held(press, Button::a) && answer_ == 0)) {
            phase_ = SaveMenuPhase::slots;
            sounds.push_back(menu_sound_effect(MenuSound::cancel));
        } else if (held(press, Button::up) || held(press, Button::down)) {
            answer_ = 1 - answer_;
            sounds.push_back(menu_sound_effect(MenuSound::move));
        } else if (held(press, Button::a)) {
            phase_ = SaveMenuPhase::leaving;
            sounds.push_back(menu_sound_effect(MenuSound::select));
        }
        return sounds;
    }
    if (phase_ == SaveMenuPhase::extra || phase_ == SaveMenuPhase::bestiary ||
        phase_ == SaveMenuPhase::player ||
        (phase_ == SaveMenuPhase::slots && has_extras() && !importing_ && held(press, Button::y))) {
        if (const auto sound = advance_extras(press, repeat, store))
            sounds.push_back(menu_sound_effect(*sound));
        return sounds;
    }
    const bool load = mode_ == SaveMenuMode::load && !importing_;
    // Saving and copying into Advance both write files. Require a separate
    // press after moving, and never let repeat change an overwrite answer.
    const bool protect_write = !load;
    if (phase_ == SaveMenuPhase::confirm) {
        const auto direction = protect_write ? press : repeat;
        if (held(direction, Button::up) || held(direction, Button::down)) {
            answer_ = 1 - answer_;
            sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_CHOICES_0 >> 8U);
            if (protect_write && !held(press, Button::b))
                return sounds;
        }
        if (held(press, Button::b) || (held(press, Button::a) && answer_)) {
            phase_ = SaveMenuPhase::slots;
            choice_.reset();
            // LOAD_INIT (C3/1D36) reselects the last save on both B and No.
            // A declined overwrite or import stays on the selected row.
            if (store && mode_ == SaveMenuMode::save)
                slots_ = store->save_destinations();
            else if (store && !refresh_load(*store, false)) {
                sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_CHOICES_0 >> 8U);
                return sounds;
            }
            if (mode_ == SaveMenuMode::load && !importing_)
                cursor_ = initial_load_cursor_;
            update_notice();
            sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_CHOICES_0 >> 8U);
        } else if (held(press, Button::a)) {
            if (store && !refresh_selection(*store)) {
                sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_BOUND_0);
                return sounds;
            }
            if (mode_ == SaveMenuMode::load)
                sounds.push_back(menu_sound_effect(MenuSound::select));
            phase_ = SaveMenuPhase::request;
        }
        return sounds;
    }
    const bool switch_bank = held(press, Button::x) || (importing_ && held(press, Button::b));
    if (store && mode_ == SaveMenuMode::load && switch_bank) {
        const bool offered = sources_.has_value();
        // X also discovers newly available originals. Keep a backup selected
        // until we actually enter Import, checking both files during refresh.
        const bool check_preview = browsing_backup_;
        if (!refresh_load(*store, check_preview)) {
            sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_CHOICES_0 >> 8U);
            return sounds;
        }
        if (offered && !sources_) {
            reject_selection("No original saves to copy");
            sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_BOUND_0);
            return sounds;
        }
    }
    if (load && switch_bank) {
        if (!sources_)
            return sounds; // Never let X+A confirm a different generation.
        browsing_backup_ = false;
    }
    if (sources_ && switch_bank) {
        importing_ = !importing_;
        if (importing_) {
            load_cursor_ = cursor_;
            cursor_ = first_loadable(*sources_).value();
        } else
            cursor_ = load_cursor_;
        update_notice();
        sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_CHOICES_0 >> 8U);
        return sounds;
    }
    if (load && cursor_ && (held(press, Button::l) || held(press, Button::r))) {
        if (store && !refresh_load(*store, true)) {
            sounds.push_back(menu_sound_effect(MenuSound::invalid));
            return sounds;
        }
        if (slots_[cursor_ - 1].previous) {
            browsing_backup_ = !browsing_backup_;
            update_notice();
            sounds.push_back(menu_sound_effect(MenuSound::move));
        } else {
            sounds.push_back(menu_sound_effect(MenuSound::invalid));
        }
        return sounds;
    }
    const unsigned count = load ? 4 : 3;
    if (held(repeat, Button::up) || held(repeat, Button::down)) {
        browsing_backup_ = false;
        cursor_ = (cursor_ + (held(repeat, Button::up) ? count - 1 : 1)) % count;
        sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_CHOICES_0 >> 8U);
        update_notice();
        if (protect_write && !held(press, Button::b))
            return sounds;
    }
    if (held(press, Button::b) && mode_ == SaveMenuMode::save) {
        sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_CHOICES_0 >> 8U);
        answer_ = 0;
        phase_ = clear_data_ ? SaveMenuPhase::confirm_skip : SaveMenuPhase::leaving;
        return sounds;
    }
    if (held(press, Button::a)) {
        if (load && cursor_ == 0) {
            choice_ = SaveMenuChoice{true, 0};
            phase_ = SaveMenuPhase::request;
            sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_CHOICES_0 & 255U);
        } else {
            if (store && !refresh_selection(*store)) {
                sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_BOUND_0);
                return sounds;
            }
            const unsigned slot = cursor_ - (load ? 1U : 0U);
            const auto& entry = displayed_slot(slot);
            if ((mode_ == SaveMenuMode::load && !entry.game) ||
                (mode_ == SaveMenuMode::save && entry.write_blocked) ||
                (mode_ == SaveMenuMode::save && !entry.game && !entry.empty())) {
                sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_BOUND_0);
                invalid_ = 8;
                update_notice();
            } else {
                choice_ = SaveMenuChoice{false, slot};
                if (importing_) {
                    // Prefer the matching slot. The store rechecks emptiness
                    // under its lock after the player confirms the destination.
                    const auto first = std::ranges::find_if(slots_, &SaveSlot::empty);
                    if (first == slots_.end()) {
                        choice_.reset();
                        hint_ = "No empty Advance slot";
                        notice_ = hint_;
                        sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_BOUND_0);
                        return sounds;
                    }
                    choice_->import_to = slots_[slot].empty()
                        ? slot : static_cast<unsigned>(first - slots_.begin());
                }
                answer_ = 0;
                if (replacing_last_clear())
                    answer_ = 1;
                if (mode_ == SaveMenuMode::load || entry.game)
                    sounds.push_back(menu_sound_effect(MenuSound::select));
                phase_ = entry.game ? SaveMenuPhase::confirm : SaveMenuPhase::request;
            }
        }
    }
    return sounds;
}
// C3/255D and C3/259D both re-enter SAVE_INIT after a successful write.
// Publish only the durable snapshot and leave the cursor on that slot.
void SaveMenu::saved(SavedGame&& game) {
    if (mode_ != SaveMenuMode::save || phase_ != SaveMenuPhase::request || !choice_)
        throw std::logic_error("No pending field save");
    cursor_ = choice_->slot;
    SaveSlot saved{std::move(game), false, {}};
    // Keep exactly what the writer published. A later external change
    // should invalidate the next selection, not our own successful save.
    saved.files = slots_.at(cursor_).files;
    slots_.at(cursor_) = std::move(saved);
    choice_.reset();
    update_notice();
    intensity_ = 0;
    phase_ = SaveMenuPhase::slots;
}
void SaveMenu::request_failed(const SaveStore* store, const std::exception& error) {
    if (phase_ != SaveMenuPhase::request)
        throw std::logic_error("Save menu has no pending request");
    const bool uncertain = dynamic_cast<const SaveUncertain*>(&error) != nullptr;
    // Recheck both lists after a late conflict. If an import may already
    // exist, show its destination instead of offering a second copy.
    if (store) {
        if (mode_ == SaveMenuMode::save)
            slots_ = store->save_destinations();
        else {
            if (uncertain && importing_) {
                cursor_ = choice_->import_to.value() + 1;
                importing_ = false;
            }
            if (!refresh_load(*store, false))
                return;
        }
    }
    std::string_view hint;
    if (mode_ == SaveMenuMode::save && slots_[cursor_].issue == SaveIssue::recovery) {
        update_notice();
        reject_selection(hint_);
        return;
    }
    if (uncertain)
        hint = "Save uncertain. Check slot";
    else if (dynamic_cast<const SaveChanged*>(&error))
        hint = "Slot changed. Review slots";
    else if (const auto* io = dynamic_cast<const std::system_error*>(&error))
        hint = io_hint(save_io_issue(io->code()));
    if (hint.empty())
        hint = mode_ == SaveMenuMode::save ? "Save failed. Check the slot" :
               importing_ ? "Import failed. Check saves" : "Load failed. Try another";
    reject_selection(hint);
    notice_ = error.what();
}
void SaveMenu::finish_request() {
    if (phase_ != SaveMenuPhase::request)
        throw std::logic_error("Save menu has no pending request");
    notice_.clear();
    hint_ = {};
    phase_ = SaveMenuPhase::leaving;
}
void SaveMenu::draw_actor(MenuCanvas& canvas, const SavedGame& saved, unsigned id,
                          bool selected, int x, int y) const {
    auto gfx = saved.roster.characters.at(id).graphics;
    if (gfx == FF6_ROM_VALUE_PARTY_ACTOR_GRAPHICS_ALIAS_0 && saved.flags.story[0x103]) gfx = 22;
    // The slot sheet only covers 23 menu identities. For other valid
    // appearances show the actual field pose with its saved palette.
    const auto& colors = gfx < actor_colors_.size() ? actor_colors_[gfx]
                                                   : field_colors_.at(saved.characters[id].palette);
    canvas.actor(actors_.at(gfx == 22 ? FF6_ROM_VALUE_PARTY_ACTOR_GRAPHICS_ALIAS_0 : gfx), selected ? colors : gray_, x, y);
}
RasterScene SaveMenu::scene() const {
    if (phase_ == SaveMenuPhase::extra || phase_ == SaveMenuPhase::player ||
        phase_ == SaveMenuPhase::bestiary)
        return extras_scene();
    if (phase_ == SaveMenuPhase::confirm_skip) {
        MenuCanvas prompt(assets_, appearance_, 32767, intensity_);
        prompt.rectangle({0, 2, 7, 26, 12});
        prompt.label(small_menu_text("Skip saving clear data?"), 24, 79, 3, 26, true);
        prompt.label(small_menu_text("You cannot return here."), 24, 95, 0, 26, true);
        prompt.label(small_menu_text("Return to slots"), 72, 119, 0, 18);
        prompt.label(small_menu_text("Skip saving"), 72, 135, 0, 18);
        prompt.cursor(52, 116 + 16 * int(answer_));
        return prompt.finish();
    }
    if (phase_ == SaveMenuPhase::confirm) {
        if (replacing_last_clear()) {
            MenuCanvas prompt(assets_, appearance_, 32767, intensity_);
            prompt.rectangle({0, 2, 7, 26, 12});
            const bool backup = !slots_[cursor_].cleared();
            prompt.label(small_menu_text(backup ? "Erase last clear backup?" :
                                                 "Overwrite last clear save?"), 24, 79, 3, 26, true);
            prompt.label(small_menu_text("Slot " + std::to_string(cursor_ + 1) +
                                         (backup ? " will lose its backup." : " will lose clear data.")),
                         24, 95, 0, 26, true);
            prompt.label(small_menu_text("Yes"), 104, 119, 0, 12);
            prompt.label(small_menu_text("No"), 104, 135, 0, 12);
            prompt.cursor(84, 116 + 16 * int(answer_));
            return prompt.finish();
        }
        const auto& saved = selected_game();
        auto roster = saved.roster;
        MainMenuView view;
        populate_party_menu(roster, view);
        view.window = {saved.skin, saved.colors[saved.skin]};
        view.font_color = 32767;
        view.steps = saved.steps;
        view.gil = saved.inventory.gil;
        view.hours = saved.menu.time.hours;
        view.minutes = saved.menu.time.minutes;
        view.intensity = intensity_;
        view.sidebar_cursor_visible = false;
        auto result = make_main_menu_scene(assets_.shared, view);
        const auto& windows = assets_.shared.windows;
        const std::array placements{windows.placements[3], windows.placements[4],
                                    windows.placements[1], windows.placements[2]};
        result.layers[1] = make_menu_windows(windows, placements, view.window);
        for (const unsigned layer : {0U, 2U})
            for (unsigned y = 0; y < FF6_ROM_VALUE_SAVE_CONFIRM_CLIP_ROW_0 * 8; ++y)
                result.layers[layer].lines[y].right = FF6_ROM_VALUE_SAVE_CONFIRM_CLIP_COLUMN_0 * 8;
        MenuCanvas overlay(assets_, view.window, 32767, intensity_);
        const auto party = current_menu_party(roster);
        for (unsigned i = 0; i < party.size(); ++i)
            if (party[i] && !view.party[i]->portrait)
                draw_actor(overlay, saved, *party[i], true,
                           view.party[i]->back_row ? 38 : 26, 29 + int(i) * 48);
        overlay.caption("gameloadyestext");
        overlay.caption("gameloadnotext");
        if (choice_->import_to) {
            overlay.text(interface_text("Copy to"), 184, 23);
            overlay.text(small_menu_text("slot " + std::to_string(*choice_->import_to + 1) + "?"), 184, 39);
        } else if (mode_ == SaveMenuMode::load && selected_slot().recovered) {
            const bool recovery = selected_slot().issue == SaveIssue::recovery &&
                                  selected_slot().files.backup.has_value();
            overlay.text(small_menu_text(recovery ? "Recover" : "Load"), 184, 23);
            overlay.text(small_menu_text(recovery ? "save?" : "backup?"), 184, 39, 3);
        } else if (mode_ == SaveMenuMode::load) {
            overlay.caption("gameloadmsgtext1");
            overlay.caption("gameloadmsgtext2");
        } else {
            overlay.caption("gamesavemsgtext1");
            overlay.caption("gamesavemsgtext2");
            overlay.caption("gamesavemsgtext3");
        }
        overlay.cursor(FF6_ROM_VALUE_SAVE_MENU_CONFIRM_CURSOR_0, FF6_ROM_VALUE_SAVE_MENU_CONFIRM_CURSOR_1 +
                       int(answer_) * FF6_ROM_VALUE_SAVE_MENU_CONFIRM_STEP_0);
        auto image = overlay.finish();
        result.layers.insert(result.layers.end(), image.layers.begin(), image.layers.end());
        result.objects = std::move(image.objects);
        return result;
    }
    MenuCanvas canvas(assets_, appearance_, 32767, intensity_);
    canvas.windows({"savetitlewindow"});
    if (clear_data_) {
        canvas.text(interface_text("Save clear data"), 24, 31);
        canvas.text(interface_text("B Skip"), 184, 31, 3);
    } else if (importing_) {
        canvas.text(interface_text("Original saves"), 24, 31);
        canvas.text(interface_text("B Back"), 184, 31, 3);
    } else if (sources_ || has_extras()) {
        canvas.caption("newgametext", 0, -80);
        if (has_extras()) canvas.text(interface_text("Y Extra"), 96, 31, 3);
        if (sources_) canvas.text(interface_text("X Import"), 168, 31, 3);
    } else
        canvas.caption(mode_ == SaveMenuMode::load ? "newgametext" : "savetitletext");
    const bool load = mode_ == SaveMenuMode::load && !importing_;
    auto result = canvas.finish();
    for (unsigned i = 0; i < 3; ++i) {
        const auto& slot = displayed_slot(i);
        const auto appearance =
            slot.game ? MenuWindowAppearance{slot.game->skin, slot.game->colors[slot.game->skin]}
                      : appearance_;
        MenuCanvas row(assets_, appearance, 32767, intensity_);
        const auto prefix = "saveslot" + std::to_string(i + 1);
        row.windows({prefix + "window"});
        // C3/171D..188D and C3/197F share the three-slot layout.
        const int dy = int(i) * FF6_ROM_VALUE_SAVE_MENU_ROW_STEP_0;
        if (slot.empty())
            row.caption(prefix + "emptytext");
        else if (!slot.game) {
            row.text(small_menu_text(unavailable_label(slot)), FF6_ROM_VALUE_SAVE_MENU_NAME_COLUMNS_0 * 8,
                     FF6_ROM_VALUE_SAVE_MENU_TEXT_ROWS_2 * 8 - 1 + dy, FF6_ROM_VALUE_PARTY_LABEL_PALETTE_0, 26);
            row.text(small_menu_text(importing_ ? "Cannot import" : "Protected"),
                     FF6_ROM_VALUE_SAVE_MENU_NAME_COLUMNS_0 * 8, FF6_ROM_VALUE_SAVE_MENU_TEXT_ROWS_3 * 8 - 1 + dy);
        } else {
            const auto& saved = *slot.game;
            const auto party = current_menu_party(saved.roster);
            const auto who =
                std::find_if(party.begin(), party.end(), [](auto id) { return id.has_value(); });
            const auto& c = saved.roster.characters[**who];
            row.text(assets_.shared.actor_names(c), FF6_ROM_VALUE_SAVE_MENU_NAME_COLUMNS_0 * 8,
                     FF6_ROM_VALUE_SAVE_MENU_TEXT_ROWS_2 * 8 - 1 + dy);
            if (slot.write_blocked && mode_ == SaveMenuMode::save)
                row.label(small_menu_text("Protected"), FF6_ROM_VALUE_SAVE_MENU_ACTOR_X_0,
                          90 + dy, FF6_ROM_VALUE_PARTY_LABEL_PALETTE_0, 10, true);
            else if (slot.recovered && slot.issue == SaveIssue::recovery && slot.files.backup)
                row.label(small_menu_text("Recovery"), FF6_ROM_VALUE_SAVE_MENU_ACTOR_X_0,
                          90 + dy, FF6_ROM_VALUE_PARTY_LABEL_PALETTE_0, 10, true);
            else if (slot.recovered)
                row.label(small_menu_text("Backup"), FF6_ROM_VALUE_SAVE_MENU_ACTOR_X_0,
                          90 + dy, FF6_ROM_VALUE_PARTY_LABEL_PALETTE_0, 10, true);
            if (slot.cleared())
                row.label(small_menu_text("Clear"), 176, 90 + dy, 3, 8, true);
            row.caption(prefix + "timetext", FF6_ROM_VALUE_PARTY_LABEL_PALETTE_0);
            row.caption(prefix + "timecolontext");
            row.caption(prefix + "leveltext", FF6_ROM_VALUE_PARTY_LABEL_PALETTE_0);
            row.caption(prefix + "hpslashtext");
            row.number(saved.menu.time.hours, 2, FF6_ROM_VALUE_SAVE_MENU_TEXT_COLUMNS_0 * 8,
                       FF6_ROM_VALUE_SAVE_MENU_TEXT_ROWS_0 * 8 - 1 + dy);
            row.text(menu_number(saved.menu.time.minutes, 3, 2, true),
                     FF6_ROM_VALUE_SAVE_MENU_TEXT_COLUMNS_1 * 8, FF6_ROM_VALUE_SAVE_MENU_TEXT_ROWS_1 * 8 - 1 + dy);
            row.number(c.level, 2, FF6_ROM_VALUE_SAVE_MENU_TEXT_COLUMNS_2 * 8,
                       FF6_ROM_VALUE_SAVE_MENU_TEXT_ROWS_2 * 8 - 1 + dy);
            row.number(c.hp.current, 4, FF6_ROM_VALUE_SAVE_MENU_TEXT_COLUMNS_3 * 8,
                       FF6_ROM_VALUE_SAVE_MENU_TEXT_ROWS_3 * 8 - 1 + dy);
            row.number(maximum_vital(c.hp, 9999), 4, FF6_ROM_VALUE_SAVE_MENU_TEXT_COLUMNS_4 * 8,
                       FF6_ROM_VALUE_SAVE_MENU_TEXT_ROWS_3 * 8 - 1 + dy);
            for (unsigned j = 0; j < 4; ++j)
                if (party[j])
                    draw_actor(row, saved, *party[j], cursor_ == i + (load ? 1U : 0U),
                               FF6_ROM_VALUE_SAVE_MENU_ACTOR_X_0 + int(j) * (FF6_ROM_VALUE_SAVE_MENU_ACTOR_X_1 - FF6_ROM_VALUE_SAVE_MENU_ACTOR_X_0),
                               (FF6_ROM_VALUE_SAVE_MENU_TEXT_ROWS_0 * 8 - FF6_ROM_VALUE_SAVE_MENU_ACTOR_Y_DIFFERENCE_0) + dy);
        }
        auto image = row.finish();
        result.layers.insert(result.layers.end(), image.layers.begin(), image.layers.end());
        result.objects->sprites.insert(result.objects->sprites.end(),
                                       image.objects->sprites.begin(),
                                       image.objects->sprites.end());
    }
    MenuCanvas overlay(assets_, appearance_, 32767, intensity_);
    overlay.cursor(FF6_ROM_VALUE_SAVE_MENU_SLOT_CURSOR_0,
                   load
                       ? (cursor_ ? FF6_ROM_VALUE_SAVE_MENU_SLOT_CURSOR_2 + int(cursor_ - 1) * FF6_ROM_VALUE_SAVE_MENU_ROW_STEP_0
                                  : FF6_ROM_VALUE_SAVE_MENU_SLOT_CURSOR_1)
                       : FF6_ROM_VALUE_SAVE_MENU_SLOT_CURSOR_2 + int(cursor_) * FF6_ROM_VALUE_SAVE_MENU_ROW_STEP_0);
    if (!hint_.empty()) {
        overlay.rectangle({0, 1, 26, 28, 1});
        overlay.label(small_menu_text(hint_), 16, 215, 0, 28, true);
    }
    auto image = overlay.finish();
    result.layers.insert(result.layers.end(), image.layers.begin(), image.layers.end());
    result.objects->sprites.insert(result.objects->sprites.begin(), image.objects->sprites.begin(),
                                   image.objects->sprites.end());
    return result;
}
} // namespace ff6
