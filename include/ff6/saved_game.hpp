#pragma once
#include "ff6/field_loop.hpp"
#include "ff6/sha256.hpp"
#include <memory>
#include <filesystem>
#include <stdexcept>
#include <system_error>
namespace ff6 {
// Save points retain semantic game state, not suspended routines or an emulated
// memory image. Loading reconstructs field presentation and runs map startup.
struct SavedFieldCharacter {
    FieldCharacterLocation location;
    std::uint8_t palette = 0, facing = 0;
    FieldRide ride = FieldRide::none;
    bool rider_visible = false;
    bool operator==(const SavedFieldCharacter&) const = default;
};
struct SavedGame {
    std::optional<WorldState> world;
    std::optional<FieldTilePosition> parked_airship;
    std::optional<WorldFlightResume> airship_resume;
    bool world_minimap = true, terra_magic_pending = false;
    Roster roster;
    Inventory inventory;
    FieldFlags flags;
    std::array<std::uint16_t, 8> event_variables{};
    std::array<FieldEventTimer, 4> timers{};
    std::array<std::uint8_t, 20> battle_variables{};
    std::bitset<512> encountered_formations;
    GameMenuState menu;
    InputSettings input;
    WindowPalettes colors{};
    std::uint8_t skin = 0;
    Rgb555 font_color = 32767;
    std::uint32_t steps = 0;
    std::array<SavedFieldCharacter, 16> characters{};
    FieldDestination destination, parent;
    FieldTilePosition scroll;
    std::uint8_t leader = 0, terrain_level = 1, map_song = 0, field_random = 0;
    FieldEntranceMemory travel;
    FieldBattleRandom battle_random;
    std::uint16_t encounter_counter = 0, doom_gaze_hp = 0;
    std::bitset<16> battle_conditions;
    BattleCommandRules battle_rules;
    // Reserved compatibility tail for the future SRAM adapter. Native captures
    // leave it empty; gameplay never reads it as state or executes its bytes.
    Bytes original_slot;
    std::array<std::uint8_t, 4> party_levels{1, 1, 1, 1};
    std::optional<AdvanceProgress> advance;
};
enum class SaveIssue {
    none, damaged, unreadable, incompatible, newer, adventures, revision,
    permission, read_only, no_space, folder, recovery
};
SaveIssue save_io_issue(std::error_code error);
// An incompatible slot is still valid for another build. Do not recover
// an older file over it or treat it as an empty destination.
struct IncompatibleSave : std::invalid_argument {
    explicit IncompatibleSave(const char* message, SaveIssue reason = SaveIssue::incompatible)
        : std::invalid_argument(message), issue(reason) {}
    SaveIssue issue;
};
enum class SaveBank { vanilla, advance };
// No files have been published when another writer owns the bank.
struct SaveBusy : std::runtime_error {
    SaveBusy() : std::runtime_error("Save folder busy. Try again") {}
};
// The new primary is visible, but its directory entry may not be durable.
struct SaveUncertain : std::system_error {
    using std::system_error::system_error;
};
void validate_saved_game(const SavedGame& game);
Bytes encode_saved_game(const SavedGame& game);
SavedGame decode_saved_game(ByteView bytes);
SavedGame capture_saved_game(const FieldLoopSeed& seed);
FieldLoop restore_saved_game(const ContentPack& pack, const SavedGame& game);
// RestartGame retains only level/experience for matching character identities.
// Inventory, story progress, learned magic and equipment come from the save.
SavedGame retain_game_over_progress(SavedGame saved, const Roster& defeated,
                                    const PartyData& growth);
// Keep the two on-disk identities separate from
// the migrated game shown by the menu, including missing vs damaged files.
struct SaveFiles {
    std::optional<Digest> primary, backup;
    bool backup_valid = false, backup_cleared = false;
    bool operator==(const SaveFiles&) const = default;
};
struct SaveChanged : std::runtime_error {
    SaveChanged() : std::runtime_error("Slot changed. Review slots") {}
};
struct SaveSlot {
    std::optional<SavedGame> game;
    bool recovered = false;
    std::string error;
    bool write_blocked = false;
    SaveIssue issue = SaveIssue::none;
    bool cleared() const { return game && game->advance && game->advance->game_cleared; }
    SaveFiles files{};
    // Load can preview this generation without changing the current game,
    // the automatic recovery choice or the saves visible to title extras.
    std::shared_ptr<const SaveSlot> previous{};
    // Keep the last Load-visible clear even if a different slot has a hidden
    // clear backup. When losing a backup, any other recoverable clear suffices.
    bool has_clear(bool include_backup) const {
        return cleared() || (include_backup && files.backup_cleared);
    }
    bool empty() const {
        return !game && !recovered && !write_blocked && issue == SaveIssue::none && error.empty();
    }
};
enum class SaveIntent { normal, replace_last_clear, retry_flush };
// Each slot is independently published. A validated previous version survives
// interrupted writes, and corruption is reported separately from an empty slot.
class SaveStore {
  public:
    using WriteResult = SaveFiles;
    explicit SaveStore(std::filesystem::path folder, SaveBank bank = SaveBank::vanilla,
                       bool adventures_enabled = false);
    std::array<SaveSlot, 3> read() const;
    std::array<SaveSlot, 3> save_destinations() const;
    std::optional<unsigned> last_saved_slot() const;
    // The menu supplies the destination it showed to the player, including
    // vacant slots. Check it again under the same lock used for publication.
    WriteResult write(unsigned slot, const SavedGame& game, const SaveSlot* preview = nullptr,
                      SaveIntent intent = SaveIntent::normal) const;
    // All API slots are 0..2, displayed as 1..3. Copy a valid current
    // vanilla slot only into an empty Advance slot, leaving both banks'
    // previous saves intact.
    std::array<SaveSlot, 3> import_sources() const;
    void import_vanilla(unsigned source_slot, unsigned destination_slot,
                        const SavedGame* preview = nullptr) const;
    const std::filesystem::path& folder() const {
        return folder_;
    }

  private:
    void check_compatible(const SavedGame& game) const;
    SaveSlot inspect_slot(unsigned slot, bool saving, Bytes* current = nullptr,
                          bool reconcile = true) const;
    WriteResult publish_slot(unsigned slot, const SavedGame& game, const SaveSlot* preview,
                             bool importing, SaveIntent intent) const;
    std::filesystem::path folder_;
    SaveBank bank_;
    bool adventures_enabled_;
};
} // namespace ff6
