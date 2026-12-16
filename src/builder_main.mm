#include "ff6/advance.hpp"
#include "ff6/content.hpp"
#include "ff6/optional_mods.hpp"
#include "ff6/switch_music_build.hpp"
#include "ff6/switch_text.hpp"
#include "ff6/pixel_dash.hpp"
#include "ff6/switch_package.hpp"
#include "ps1_movies.hpp"
#include "ff6/io.hpp"
#include "ff6/rom_material.hpp"
#include "builder_icon.hpp"
#include "builder_install.hpp"
#include "builder_progress.hpp"
#include "builder_inputs.hpp"
#import "builder_checks.hpp"
#include "macos_game_bundle.hpp"
#import <AppKit/AppKit.h>
#import "builder_theme.hpp"
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <filesystem>
#include <functional>
#include <iostream>
#include <stdio.h>
#include <system_error>
#include <unistd.h>

namespace {
namespace fs = std::filesystem;

enum Preset : NSInteger { originalPreset, allPreset, customPreset };
constexpr std::uint8_t advance_available = ff6::advance_mask;

struct AdvanceOption {
    ff6::AdvanceFeature feature;
    std::string_view flag;
    const char* identifier;
    const char* title;
    const char* detail;
    constexpr std::uint8_t bit() const { return static_cast<std::uint8_t>(feature); }
};
constexpr AdvanceOption advance_options[] = {
    {ff6::AdvanceFeature::adventures, "--gba-adventures", "gba_adventures_v1", "Additional adventures (preview)",
     "Four new Espers, the Dragons’ Den and the Soul Shrine."},
    {ff6::AdvanceFeature::bestiary, "--gba-bestiary", "gba_bestiary_v1", "Bestiary",
     "Browse monsters encountered on your journey."},
    {ff6::AdvanceFeature::music_player, "--gba-music-player", "gba_music_player_v1", "Music Player",
     "Listen to music outside the main adventure."},
};
struct AdvanceSelection {
    fs::path rom;
    std::uint8_t flags = 0;
    void validate() const {
        if (flags & ~advance_available)
            throw std::invalid_argument("Unknown Game Boy Advance option.");
        if (flags && rom.empty())
            throw std::invalid_argument("Choose a US Final Fantasy VI Advance ROM with --gba-rom.");
        if (!flags && !rom.empty())
            throw std::invalid_argument("Select at least one Game Boy Advance feature with --gba-rom.");
    }
};

void signing_task(NSArray<NSString*>* arguments) {
    NSTask* task = [[NSTask alloc] init];
    task.executableURL = [NSURL fileURLWithPath:@"/usr/bin/codesign"];
    task.arguments = arguments;
    NSPipe* errors = [NSPipe pipe];
    task.standardError = errors;
    NSError* launch_error = nil;
    if (![task launchAndReturnError:&launch_error]) {
        throw std::runtime_error(launch_error.localizedDescription.UTF8String);
    }
    NSData* data = [errors.fileHandleForReading readDataToEndOfFile];
    [task waitUntilExit];
    if (task.terminationStatus != 0) {
        NSString* message = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
        throw std::runtime_error(message ? message.UTF8String : "Code signing failed");
    }
}

// Game Mode eligibility belongs to the signed application. Give the
// restored executable a second launch identity, sharing all game data.
void install_low_power_host(const fs::path& staged) {
    const auto host = staged / macos_game::low_power_app;
    fs::create_directories(host / "Contents/MacOS");
    fs::create_directories(host / "Contents/Resources");
    for (const auto& file : {"Contents/MacOS/ff6-game", "Contents/Resources/GameIcon.icns"})
        fs::copy_file(staged / file, host / file);
    NSString* app = [NSString stringWithUTF8String:host.c_str()];
    NSURL* source = [NSURL fileURLWithPath:[NSString stringWithUTF8String:(staged / "Contents/Info.plist").c_str()]];
    NSError* error = nil;
    NSMutableDictionary* info = [[NSDictionary dictionaryWithContentsOfURL:source error:&error] mutableCopy];
    if (!info) throw std::runtime_error("Could not read the game launch settings");
    info[@"CFBundleIdentifier"] = [NSString stringWithUTF8String:macos_game::low_power_id];
    info[@"LSSupportsGameMode"] = @NO;
    NSURL* target = [[NSURL fileURLWithPath:app] URLByAppendingPathComponent:@"Contents/Info.plist"];
    if (![info writeToURL:target error:&error])
        throw std::runtime_error(error.localizedDescription.UTF8String);
    signing_task(@[ @"--force", @"--sign", @"-", app ]);
}

fs::path check_music_decoder() {
    const auto path = fs::path(NSBundle.mainBundle.bundlePath.UTF8String) / "Contents/Frameworks/ff6-hca.dylib";
    if (!fs::is_regular_file(fs::symlink_status(path)))
        throw std::runtime_error("Bundled music decoder is missing. Rebuild or reinstall FFVI Builder.");
    return path;
}

fs::path check_converter() {
    const auto converter = fs::path(NSBundle.mainBundle.bundlePath.UTF8String) / "Contents/Helpers/ffmpeg";
    if (!fs::is_regular_file(converter) || access(converter.c_str(), X_OK) != 0)
        throw std::runtime_error("Bundled media converter is missing. Rebuild or reinstall FFVI Builder.");
    return converter;
}

fs::path build_game(const fs::path& rom_path, const fs::path& folder,
                    const fs::path& japanese_title_rom,
                    const fs::path& japanese_restoration_rom,
                    const ff6::SwitchMusicBuildOptions& switch_music,
                    const fs::path& translation_nsp, const fs::path& dash_nsp,
                    const ff6::DiscMovies& movies,
                    const AdvanceSelection& advance,
                    const std::optional<builder::Installation>& previous,
                    bool allow_option_changes,
                    const std::function<bool()>& cancelled,
                    const builder::Reporter& report) {
    using builder::Phase;
    const bool music = !switch_music.nsp.empty();
    const builder::Progress progress(movies.opening, movies.ending, music, report);
    progress(Phase::check, "Checking the selected options…");
    const auto checkpoint = [&] {
        if (cancelled())
            throw std::runtime_error("Build cancelled; no completed output was published.");
    };
    advance.validate();
    if (music || (translation_nsp.empty() && dash_nsp.empty())) switch_music.validate();
    const auto& base = music ? switch_music.nsp : translation_nsp.empty() ? dash_nsp : translation_nsp;
    if ((!base.empty() && switch_music.keys.empty()) ||
        (!translation_nsp.empty() && translation_nsp != base) ||
        (!dash_nsp.empty() && dash_nsp != base))
        throw std::invalid_argument("Choose one Switch base NSP and key file for the selected features.");
    const auto decoder = music ? check_music_decoder() : fs::path{};
    const auto converter = movies.enabled() ? check_converter() : fs::path{};
    if (!fs::is_directory(folder) || access(folder.c_str(), W_OK | X_OK) != 0)
        throw std::runtime_error("Choose a writable output folder.");
    const auto destination = folder / builder::game_name;
    if (previous) {
        progress(Phase::check, "Verifying the installed game…");
        if (!allow_option_changes) {
            builder::Features selected;
            if (!japanese_title_rom.empty()) selected.insert("jp_snes_title_v1");
            if (!japanese_restoration_rom.empty()) selected.insert("jp_snes_restoration_v1");
            if (movies.opening) selected.insert(ff6::opening_movie);
            if (movies.ending) selected.insert(ff6::ending_movie);
            if (music) selected.insert("pr_opera_en_v1");
            if (!translation_nsp.empty()) selected.insert("pr_text_en_v1");
            if (!dash_nsp.empty()) selected.insert("pr_dash_v1");
            for (const auto& option : advance_options)
                if (advance.flags & option.bit()) selected.insert(option.identifier);
            if (previous->features != selected)
                throw std::runtime_error("Supply the same options as the installed game, or review changes in the Builder.");
        }
        builder::check_target(destination, *previous);
        signing_task(@[ @"--verify", @"--deep", @"--strict",
                        [NSString stringWithUTF8String:fs::absolute(destination).c_str()] ]);
    } else if (fs::symlink_status(destination).type() != fs::file_type::not_found) {
        throw std::runtime_error("Final Fantasy VI.app already exists. Choose another folder.");
    }
    builder::needs_notices(folder, previous.has_value(),
                           fs::path(NSBundle.mainBundle.resourcePath.UTF8String) / builder::notices_name);
    checkpoint();
    // GUI checks are advisory. Validate every selected input again on the
    // build worker and consume the verified bytes or open package directly.
    progress(Phase::check, "Checking the US SNES ROM…");
    const auto rom = builder::read_us(rom_path);
    ff6::Bytes title, artwork, gba, disc;
    if (!japanese_title_rom.empty() || !japanese_restoration_rom.empty()) {
        checkpoint();
        progress(Phase::check, "Checking Japanese SNES artwork…");
        if (!japanese_title_rom.empty()) title = builder::read_cartridge(japanese_title_rom, true);
        if (!japanese_restoration_rom.empty()) artwork = japanese_restoration_rom == japanese_title_rom ?
            title : builder::read_cartridge(japanese_restoration_rom, true);
    }
    if (advance.flags) {
        checkpoint();
        progress(Phase::check, "Checking the US Game Boy Advance ROM…");
        gba = builder::read_cartridge(advance.rom, false);
    }
    std::unique_ptr<ff6::SwitchMusicPackage> package;
    if (!base.empty()) {
        checkpoint();
        progress(Phase::check, "Checking the Switch base game and key file…");
        package = builder::open_switch(base, switch_music.keys, checkpoint);
    }
    if (movies.enabled()) {
        checkpoint();
        progress(Phase::check, "Checking the PlayStation disc image…");
        disc = ff6::read_movie_disc(movies.disc);
    }
    checkpoint();
    progress(Phase::extract, "Extracting the original game…");
    auto pack = ff6::extract(rom);
    if (!title.empty()) {
        checkpoint();
        progress(Phase::extract, "Preparing Japanese title artwork…");
        ff6::add_japanese_title_mod(pack, std::move(title));
    }
    if (!artwork.empty()) {
        checkpoint();
        progress(Phase::extract, "Restoring Japanese artwork…");
        ff6::add_japanese_restoration_mod(pack, std::move(artwork));
    }
    const auto native_materials = ff6::extract_rom_materials(rom);
    checkpoint();

    // Preserve canonical resource order while checking selected content
    // before processing movies or music.
    if (music) {
        checkpoint();
        progress(Phase::extract, "Preparing Opera lyrics and timings…");
        pack.resources.push_back({std::string(ff6::pixel_opera_resource), ff6::extract_switch_opera(*package)});
    }
    if (!translation_nsp.empty()) {
        checkpoint();
        progress(Phase::extract, "Preparing Pixel Remaster English text…");
        ff6::add_switch_text(pack, *package, checkpoint);
    }
    if (!dash_nsp.empty()) {
        checkpoint();
        progress(Phase::extract, "Reading Pixel Remaster movement timings…");
        pack.resources.push_back({std::string(ff6::pixel_dash_resource), package->dash_timing()});
    }
    if (advance.flags) {
        checkpoint();
        progress(Phase::extract, "Preparing Game Boy Advance features…");
        for (auto& resource : ff6::extract_advance_resources(gba, advance.flags))
            pack.resources.push_back(std::move(resource));
    }
    checkpoint();
    progress(Phase::extract, "Verifying the game content…");
    const auto bytes = ff6::encode_pack(pack);
    ff6::verify_canonical(ff6::decode_pack(bytes));
    const auto manifest = ff6::manifest_json(pack);
    checkpoint();

    const auto staging = folder / (std::string(".ffvi-build-") + [NSUUID UUID].UUIDString.UTF8String);
    if (!fs::create_directory(staging))
        throw std::runtime_error("Could not create a private build directory.");
    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code ignored;
            fs::remove_all(path, ignored);
        }
    } cleanup{staging};
    ff6::build_disc_movies(movies, std::move(disc), staging, converter, cancelled, [&](bool opening) {
        progress(opening ? Phase::opening : Phase::ending,
                 opening ? "PlayStation opening movie…" : "PlayStation ending movie…");
    });
    if (music) {
        progress(Phase::soundtrack, "Reading the Pixel Remaster music catalog…");
        ff6::build_switch_music(*package, staging / "PixelMusic", cancelled,
            [&](std::size_t done, std::size_t count) {
                progress(Phase::soundtrack, "Pixel Remaster track " + std::to_string(done + 1) +
                         " of " + std::to_string(count), done, count);
            });
    }
    package.reset();
    checkpoint();
    const auto staged = staging / destination.filename();
    const fs::path resources(NSBundle.mainBundle.resourcePath.UTF8String);
    progress(Phase::assemble, "Writing the app and its resources…");
    fs::copy(resources / "GameTemplate.app", staged, fs::copy_options::recursive);
    progress(Phase::assemble, "Restoring native tables from the supplied ROM…");
    const auto executable = staged / "Contents/MacOS/ff6-game";
    const auto restoration = ff6::decode_native_restoration(
        ff6::read_file(resources / "ff6-game.ff6restore"));
    const auto restored = ff6::restore_native_image(ff6::read_file(executable),
                                                   restoration, native_materials);
    const auto replacement = executable.string() + ".restored";
    ff6::write_new_file(replacement, restored);
    fs::permissions(replacement, fs::status(executable).permissions());
    fs::rename(replacement, executable);
    checkpoint();
    const auto content = staged / "Contents/Resources";
    if (movies.enabled())
        fs::rename(staging / ff6::movie_directory, content / ff6::movie_directory);
    ff6::write_new_file(content / "content.ff6pack", bytes);
    ff6::write_new_file(content / "content-manifest.json",
                        ff6::Bytes(manifest.begin(), manifest.end()));
    if (music) {
        fs::rename(staging / "PixelMusic", content / "PixelMusic");
        const auto frameworks = staged / "Contents/Frameworks";
        fs::create_directory(frameworks);
        fs::copy_file(decoder, frameworks / decoder.filename());
        fs::copy_file(resources / "FFmpeg/COPYING.LGPLv2.1", content / "COPYING.LGPLv2.1");
    }
    checkpoint();
    progress(Phase::assemble, "Creating the game icon and launch helper…");
    ff6::install_game_icon(pack, staged);
    install_low_power_host(staged);
    checkpoint();
    progress(Phase::sign, "Signing and checking the completed app…");
    NSString* app = [NSString stringWithUTF8String:staged.c_str()];
    signing_task(@[ @"--force", @"--sign", @"-", app ]);
    signing_task(@[ @"--verify", @"--deep", @"--strict", app ]);
    ff6::verify_canonical(ff6::decode_pack(ff6::read_file(content / "content.ff6pack")));
    checkpoint();

    if (previous && !allow_option_changes && builder::inspect(staged).features != previous->features)
        throw std::runtime_error("Supply the same options as the installed game, or review changes in the Builder.");
    checkpoint();
    progress(Phase::publish, previous ? "Keeping the previous app and installing the update…" : "Installing Final Fantasy VI.app…");
    builder::publish(staged, destination, previous, resources / builder::notices_name);
    progress(Phase::complete, previous ? "Game rebuilt. Previous app kept." : "Game built.");
    return destination;
}
} // namespace

@interface BuilderDelegate : NSObject <NSApplicationDelegate, NSWindowDelegate> {
    std::atomic_bool cancellation_;
}
@property(strong) NSWindow* window;
@property(strong) NSTextField* romField;
@property(strong) NSTextField* outputField;
@property(strong) NSTextField* status;
@property(strong) NSTextField* detail;
@property(strong) NSSegmentedControl* preset;
@property(copy) NSArray<NSString*>* customFeatures;
@property(strong) FFBuilderChecks* checks;
@property(strong) NSButton* japaneseTitleCheck;
@property(strong) NSButton* japaneseRestorationCheck;
@property(strong) NSButton* japaneseRomButton;
@property(strong) NSTextField* japaneseRomField;
@property(strong) NSMutableDictionary<NSString*, NSString*>* paths;
@property(strong) NSDictionary<NSString*, NSButton*>* options;
@property(strong) NSButton* existingButton;
@property(strong) NSButton* rememberCheck;
@property(strong) NSUserDefaults* preferences;
@property(strong) NSTextField* destinationHint;
@property(strong) NSButton* openingCheck;
@property(strong) NSButton* endingCheck;
@property(strong) NSButton* discButton;
@property(strong) NSTextField* discField;
@property(strong) NSButton* switchMusicCheck;
@property(strong) NSButton* switchTextCheck;
@property(strong) NSButton* switchDashCheck;
@property(strong) NSArray<NSButton*>* switchInputButtons;
@property(strong) NSArray<NSTextField*>* switchInputFields;
@property(strong) NSArray<NSButton*>* advanceChecks;
@property(strong) NSButton* advanceRomButton;
@property(strong) NSTextField* advanceRomField;
@property(strong) NSButton* buildButton;
@property(strong) NSButton* romButton;
@property(strong) NSButton* folderButton;
@property(strong) NSButton* cancelButton;
@property(strong) NSProgressIndicator* progress;
@property BOOL busy;
@end

@implementation BuilderDelegate
- (void)applicationDidFinishLaunching:(NSNotification*)notification {
    (void)notification;
    cancellation_ = false;
    self.window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 900, 724)
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                  NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskFullSizeContentView
        backing:NSBackingStoreBuffered defer:NO];
    self.window.title = @"FFVI Builder";
    self.window.titleVisibility = NSWindowTitleHidden;
    self.window.titlebarAppearsTransparent = YES;
    self.window.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    self.window.delegate = self;
    NSView* root = FFBuilderBackdrop(NSMakeRect(0,0,900,724));
    self.window.contentView = root;
    [self.window center];

    FFBuilderLabel(root, @"MACOS  /  BUILDER", NSMakeRect(32,681,680,18), 11,
                   NSFontWeightBold, FFBuilderAccent());
    NSTextField* heading = FFBuilderLabel(root, @"Final Fantasy VI", NSMakeRect(30,632,680,46),
                                          36, NSFontWeightRegular, FFBuilderInk());
    NSFont* titleFont = [NSFont fontWithName:@"Baskerville" size:38];
    if (titleFont) heading.font = titleFont;
    FFBuilderLabel(root, @"A classic adventure. Made for your Mac.", NSMakeRect(33,610,680,23),
                   15, NSFontWeightRegular, FFBuilderMuted());

    FFBuilderLabel(root, @"BUILD PRESET", NSMakeRect(398,671,330,18), 11,
                   NSFontWeightBold, FFBuilderAccent());
    self.preset = [NSSegmentedControl segmentedControlWithLabels:@[@"Original SNES", @"All Features", @"Custom"]
        trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(presetChanged:)];
    self.preset.frame = NSMakeRect(394,627,344,36);
    self.preset.segmentDistribution = NSSegmentDistributionFillEqually;
    self.preset.font = [NSFont systemFontOfSize:13 weight:NSFontWeightMedium];
    self.preset.selectedSegmentBezelColor = [NSColor colorWithSRGBRed:.08 green:.43 blue:.82 alpha:1];
    [self.preset setAccessibilityLabel:@"Build preset"];
    self.preset.toolTip = @"Custom restores your last manual selection. Switching presets keeps your file locations.";
    [root addSubview:self.preset];

    NSView* source = FFBuilderPanel(root, NSMakeRect(28,386,354,204));
    FFBuilderLabel(source, @"01", NSMakeRect(22,157,30,22), 13, NSFontWeightBold, FFBuilderAccent());
    FFBuilderLabel(source, @"Game source", NSMakeRect(54,153,276,27), 20, NSFontWeightSemibold, FFBuilderInk());
    FFBuilderLabel(source, @"Final Fantasy III · USA Rev 1", NSMakeRect(22,127,310,21),
                   13, NSFontWeightRegular, FFBuilderMuted());
    self.romField = FFBuilderLabel(source, @"No game ROM selected", NSMakeRect(22,84,310,24),
                                    14, NSFontWeightMedium, FFBuilderInk());
    self.romField.lineBreakMode = NSLineBreakByTruncatingMiddle;
    self.romButton = FFBuilderButton(source, @"Choose game ROM…", @"doc.badge.plus", self,
                                     @selector(chooseRom:), NSMakeRect(22,26,310,40));

    NSView* destination = FFBuilderPanel(root, NSMakeRect(28,170,354,200));
    FFBuilderLabel(destination, @"02", NSMakeRect(22,153,30,22), 13, NSFontWeightBold, FFBuilderAccent());
    FFBuilderLabel(destination, @"Destination", NSMakeRect(54,149,276,27), 20, NSFontWeightSemibold, FFBuilderInk());
    self.destinationHint = FFBuilderLabel(destination, @"Save Final Fantasy VI.app here.", NSMakeRect(22,123,310,21),
                   13, NSFontWeightRegular, FFBuilderMuted());
    self.outputField = FFBuilderLabel(destination, @"No folder selected", NSMakeRect(22,80,310,24),
                                       14, NSFontWeightMedium, FFBuilderInk());
    self.outputField.lineBreakMode = NSLineBreakByTruncatingMiddle;
    self.folderButton = FFBuilderButton(destination, @"New folder…", @"folder", self,
                                        @selector(chooseFolder:), NSMakeRect(22,24,141,40));
    self.existingButton = FFBuilderButton(destination, @"Existing game…", @"arrow.triangle.2.circlepath", self,
                                          @selector(chooseExisting:), NSMakeRect(170,24,162,40));
    self.existingButton.toolTip = @"Choose Final Fantasy VI.app to load its options and rebuild it.";

    NSView* mods = FFBuilderPanel(root, NSMakeRect(398,170,474,420));
    FFBuilderLabel(mods, @"03", NSMakeRect(22,373,30,22), 13, NSFontWeightBold, FFBuilderAccent());
    FFBuilderLabel(mods, @"Optional features", NSMakeRect(54,369,390,27), 20, NSFontWeightSemibold, FFBuilderInk());
    NSScrollView* optionalScroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(0,16,474,338)];
    optionalScroll.hasVerticalScroller = YES;
    optionalScroll.autohidesScrollers = NO;
    optionalScroll.drawsBackground = NO;
    NSView* optionalDocument = [[NSView alloc] initWithFrame:NSMakeRect(0,0,454,1150)];
    optionalScroll.documentView = optionalDocument;
    [mods addSubview:optionalScroll];
    mods = [[NSView alloc] initWithFrame:NSMakeRect(0,468,454,682)];
    [optionalDocument addSubview:mods];
    FFBuilderLabel(mods, @"JAPANESE SNES", NSMakeRect(22,640,430,19), 11, NSFontWeightBold, FFBuilderAccent());
    self.japaneseTitleCheck = [NSButton checkboxWithTitle:@"Final Fantasy VI title artwork"
                                                   target:self action:@selector(optionalModsChanged:)];
    self.japaneseTitleCheck.frame = NSMakeRect(20,608,432,26);
    self.japaneseTitleCheck.font = [NSFont systemFontOfSize:15 weight:NSFontWeightSemibold];
    self.japaneseTitleCheck.contentTintColor = FFBuilderInk();
    self.japaneseTitleCheck.state = NSControlStateValueOff;
    self.japaneseTitleCheck.toolTip = @"Orange VI logo and Magitek illustration. Skips the white III splash; all game text stays English. Requires your Japanese SNES ROM.";
    [mods addSubview:self.japaneseTitleCheck];
    FFBuilderLabel(mods, @"Orange VI logo + Magitek. Skips the white III splash.", NSMakeRect(42,587,410,19),
                   12, NSFontWeightRegular, FFBuilderMuted());
    self.japaneseRestorationCheck = [NSButton checkboxWithTitle:@"Restore original artwork"
                                                   target:self action:@selector(optionalModsChanged:)];
    self.japaneseRestorationCheck.frame = NSMakeRect(20,558,432,26);
    self.japaneseRestorationCheck.font = [NSFont systemFontOfSize:15 weight:NSFontWeightSemibold];
    self.japaneseRestorationCheck.contentTintColor = FFBuilderInk();
    self.japaneseRestorationCheck.state = NSControlStateValueOff;
    self.japaneseRestorationCheck.toolTip = @"Original summon, enemy and final-battle artwork, smoking effects and PUB signs. All game text and effects stay English. Requires your Japanese SNES ROM.";
    [mods addSubview:self.japaneseRestorationCheck];
    FFBuilderLabel(mods, @"Uncensored art, smoking and PUB signs. Keeps English.", NSMakeRect(42,537,410,19),
                   12, NSFontWeightRegular, FFBuilderMuted());
    self.japaneseRomField = FFBuilderLabel(mods, @"No Japanese ROM selected", NSMakeRect(22,509,430,22),
                                           13, NSFontWeightMedium, FFBuilderMuted());
    self.japaneseRomField.lineBreakMode = NSLineBreakByTruncatingMiddle;
    self.japaneseRomButton = FFBuilderButton(mods, @"Choose Japanese ROM…", @"doc.badge.plus", self,
                                             @selector(chooseJapaneseRom:), NSMakeRect(22,462,430,38));
    self.japaneseRomButton.enabled = NO;
    FFBuilderRule(mods, NSMakeRect(22,446,410,1));
    FFBuilderLabel(mods, @"NINTENDO SWITCH", NSMakeRect(22,414,410,19), 11, NSFontWeightBold, FFBuilderAccent());
    self.switchMusicCheck = [NSButton checkboxWithTitle:@"Pixel Remaster music · Preview"
                                                target:self action:@selector(optionalModsChanged:)];
    self.switchMusicCheck.frame = NSMakeRect(20,382,410,26);
    self.switchMusicCheck.font = [NSFont systemFontOfSize:15 weight:NSFontWeightSemibold];
    self.switchMusicCheck.contentTintColor = FFBuilderInk();
    self.switchMusicCheck.state = NSControlStateValueOff;
    self.switchMusicCheck.toolTip = @"74 recordings including the opening, English Opera with synchronized lyrics, Dancing Mad and the ending. Sound effects stay on SNES audio. Requires the base NSP and your own keys. Plays the original HCA recordings directly.";
    [mods addSubview:self.switchMusicCheck];
    FFBuilderLabel(mods, @"Includes English Opera vocals and original SNES effects.", NSMakeRect(42,359,388,19),
                   12, NSFontWeightRegular, FFBuilderMuted());
    self.switchTextCheck = [NSButton checkboxWithTitle:@"Pixel Remaster English text · Preview"
                                                target:self action:@selector(optionalModsChanged:)];
    self.switchTextCheck.frame = NSMakeRect(20,330,410,26);
    self.switchTextCheck.font = self.switchMusicCheck.font;
    self.switchTextCheck.contentTintColor = FFBuilderInk();
    self.switchTextCheck.state = NSControlStateValueOff;
    self.switchTextCheck.toolTip = @"Use the Switch translation for dialogue, names and menus. Music is optional. Some edition-specific text retains the SNES wording.";
    [mods addSubview:self.switchTextCheck];
    self.switchDashCheck = [NSButton checkboxWithTitle:@"Pixel Remaster dash & Sprint Shoes"
                                               target:self action:@selector(optionalModsChanged:)];
    self.switchDashCheck.frame = NSMakeRect(20,296,410,26);
    self.switchDashCheck.font = self.switchMusicCheck.font;
    self.switchDashCheck.contentTintColor = FFBuilderInk();
    self.switchDashCheck.state = NSControlStateValueOff;
    self.switchDashCheck.toolTip = @"Hold B (Backspace by default) or equip Sprint Shoes for 2x speed in towns and dungeons. Use both for 3x speed. World travel is unchanged.";
    [mods addSubview:self.switchDashCheck];
    FFBuilderLabel(mods, @"B or Sprint Shoes doubles speed. Together they triple it.", NSMakeRect(42,274,390,19),
                   12, NSFontWeightRegular, FFBuilderMuted());
    NSMutableArray<NSButton*>* buttons = [NSMutableArray array];
    NSMutableArray<NSTextField*>* fields = [NSMutableArray array];
    NSArray<NSString*>* titles = @[@"Choose base game NSP…", @"Choose prod.keys…"];
    NSArray<NSString*>* empty = @[@"No Switch package selected", @"No key file selected"];
    for (NSInteger i = 0; i < 2; ++i) {
        CGFloat y = 242 - static_cast<CGFloat>(i) * 84;
        NSTextField* field = FFBuilderLabel(mods, empty[static_cast<NSUInteger>(i)], NSMakeRect(22,y,410,22),
                                            13, NSFontWeightMedium, FFBuilderMuted());
        field.lineBreakMode = NSLineBreakByTruncatingMiddle;
        NSButton* button = FFBuilderButton(mods, titles[static_cast<NSUInteger>(i)], @"doc.badge.plus", self,
                                           @selector(chooseSwitchInput:), NSMakeRect(22,y-42,410,36));
        button.tag = i;
        button.enabled = NO;
        [fields addObject:field];
        [buttons addObject:button];
    }
    self.switchInputButtons = buttons;
    self.switchInputFields = fields;
    FFBuilderLabel(mods, @"All Switch options use the same files.", NSMakeRect(22,61,410,22),
                   12, NSFontWeightRegular, FFBuilderMuted());
    mods = [[NSView alloc] initWithFrame:NSMakeRect(0,240,454,274)];
    [optionalDocument addSubview:mods];
    FFBuilderRule(mods, NSMakeRect(22,273,410,1));
    FFBuilderLabel(mods, @"PLAYSTATION", NSMakeRect(22,243,410,19), 11, NSFontWeightBold, FFBuilderAccent());
    self.openingCheck = [NSButton checkboxWithTitle:@"Opening movie" target:self action:@selector(optionalModsChanged:)];
    self.endingCheck = [NSButton checkboxWithTitle:@"Ending movie" target:self action:@selector(optionalModsChanged:)];
    self.openingCheck.frame = NSMakeRect(20,210,210,26);
    self.endingCheck.frame = NSMakeRect(236,210,198,26);
    for (NSButton* check in @[self.openingCheck, self.endingCheck]) {
        check.font = [NSFont systemFontOfSize:15 weight:NSFontWeightSemibold];
        check.contentTintColor = FFBuilderInk();
        check.state = NSControlStateValueOff;
        [mods addSubview:check];
    }
    self.openingCheck.toolTip = @"Plays before the title. Press A, B or Start to skip.";
    self.endingCheck.toolTip = @"Press A or Start at The End to watch or replay. The full original ending stays intact.";
    FFBuilderLabel(mods, @"Opening plays at launch. Press A or Start at The End to", NSMakeRect(22,184,410,19),
                   12, NSFontWeightRegular, FFBuilderMuted());
    FFBuilderLabel(mods, @"play the ending. Both use the US Anthology FFVI v1.1 BIN.", NSMakeRect(22,164,420,19),
                   12, NSFontWeightRegular, FFBuilderMuted());
    self.discField = FFBuilderLabel(mods, @"No PlayStation disc selected", NSMakeRect(22,132,410,22),
                                    13, NSFontWeightMedium, FFBuilderMuted());
    self.discField.lineBreakMode = NSLineBreakByTruncatingMiddle;
    self.discButton = FFBuilderButton(mods, @"Choose FFVI disc image (.bin)…", @"opticaldisc", self,
                                     @selector(chooseDisc:), NSMakeRect(22,89,410,36));
    self.discButton.enabled = NO;
    FFBuilderRule(mods, NSMakeRect(22,73,410,1));
    mods = optionalDocument;
    FFBuilderLabel(mods, @"GAME BOY ADVANCE", NSMakeRect(22,283,410,19),
                   11, NSFontWeightBold, FFBuilderAccent());
    NSMutableArray<NSButton*>* advanceChecks = [NSMutableArray array];
    CGFloat row = 251;
    for (const auto& option : advance_options) {
        const bool available = (advance_available & option.bit()) != 0;
        NSString* title = [NSString stringWithUTF8String:option.title];
        NSButton* check = [NSButton checkboxWithTitle:title target:self action:@selector(optionalModsChanged:)];
        check.tag = option.bit();
        check.frame = NSMakeRect(20,row,410,26);
        check.font = [NSFont systemFontOfSize:15 weight:NSFontWeightSemibold];
        check.contentTintColor = FFBuilderInk();
        check.state = NSControlStateValueOff;
        check.enabled = available;
        [advanceChecks addObject:check];
        [mods addSubview:check];
        FFBuilderLabel(mods, [NSString stringWithUTF8String:option.detail], NSMakeRect(42,row-20,390,19),
                       12, NSFontWeightRegular, FFBuilderMuted());
        row -= 51;
    }
    self.advanceChecks = advanceChecks;
    self.advanceRomField = FFBuilderLabel(mods, @"No US Advance ROM selected", NSMakeRect(22,98,410,22),
                                          13, NSFontWeightMedium, FFBuilderMuted());
    self.advanceRomField.lineBreakMode = NSLineBreakByTruncatingMiddle;
    self.advanceRomButton = FFBuilderButton(mods, @"Choose FFVI Advance ROM (.gba)…", @"doc.badge.plus", self,
                                             @selector(chooseAdvanceRom:), NSMakeRect(22,54,410,36));
    self.advanceRomButton.enabled = NO;
    FFBuilderLabel(mods, @"Advance uses separate saves. Press X on Load to copy a save.", NSMakeRect(22,16,410,19),
                   12, NSFontWeightRegular, FFBuilderMuted());
    [optionalScroll.contentView scrollToPoint:NSMakePoint(0,optionalDocument.frame.size.height - 338)];
    [optionalScroll reflectScrolledClipView:optionalScroll.contentView];

    NSView* actions = FFBuilderPanel(root, NSMakeRect(28,28,844,118), true);
    self.status = FFBuilderLabel(actions, @"Choose your game ROM to begin.", NSMakeRect(22,72,597,23),
                                  14, NSFontWeightMedium, FFBuilderInk());
    self.detail = FFBuilderLabel(actions, @"Offline builds · Your ROMs stay untouched", NSMakeRect(22,46,597,20),
                   12, NSFontWeightRegular, FFBuilderMuted());
    FFBuilderLabel(root, @"PRERELEASE", NSMakeRect(33,6,550,15),
                   9, NSFontWeightSemibold, FFBuilderMuted());
    self.buildButton = FFBuilderButton(actions, @"Build game", @"sparkles", self,
                                       @selector(build:), NSMakeRect(644,42,178,44), true);
    self.buildButton.keyEquivalent = @"\r";
    self.cancelButton = FFBuilderButton(actions, @"Cancel", nil, self,
                                        @selector(cancel:), NSMakeRect(686,47,136,36));
    self.cancelButton.keyEquivalent = @"\x1b";
    self.cancelButton.enabled = NO;
    self.cancelButton.hidden = YES;
    self.progress = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(22,19,800,4)];
    self.progress.indeterminate = NO;
    self.progress.minValue = 0;
    self.progress.maxValue = 100;
    self.progress.hidden = YES;
    [actions addSubview:self.progress];
    self.rememberCheck = [NSButton checkboxWithTitle:@"Remember setup" target:self action:@selector(rememberChanged:)];
    self.rememberCheck.frame = NSMakeRect(22,14,310,24);
    self.rememberCheck.contentTintColor = FFBuilderInk();
    self.rememberCheck.toolTip = @"Remember options and file locations on this Mac. Uncheck to forget them.";
    [actions addSubview:self.rememberCheck];
    self.preset.nextKeyView = self.romButton;
    self.romButton.nextKeyView = self.folderButton;
    self.folderButton.nextKeyView = self.existingButton;
    self.existingButton.nextKeyView = self.japaneseTitleCheck;
    self.japaneseTitleCheck.nextKeyView = self.japaneseRestorationCheck;
    self.japaneseRestorationCheck.nextKeyView = self.japaneseRomButton;
    self.japaneseRomButton.nextKeyView = self.switchMusicCheck;
    self.switchMusicCheck.nextKeyView = self.switchTextCheck;
    self.switchTextCheck.nextKeyView = self.switchDashCheck;
    self.switchDashCheck.nextKeyView = self.switchInputButtons[0];
    self.switchInputButtons[0].nextKeyView = self.switchInputButtons[1];
    self.switchInputButtons[1].nextKeyView = self.openingCheck;
    self.openingCheck.nextKeyView = self.endingCheck;
    self.endingCheck.nextKeyView = self.discButton;
    NSButton* previous = self.discButton;
    for (NSButton* check in self.advanceChecks) {
        previous.nextKeyView = check;
        previous = check;
    }
    previous.nextKeyView = self.advanceRomButton;
    self.advanceRomButton.nextKeyView = self.rememberCheck;
    self.rememberCheck.nextKeyView = self.buildButton;
    self.buildButton.nextKeyView = self.cancelButton;
    self.cancelButton.nextKeyView = self.preset;
    self.window.initialFirstResponder = self.romButton;
    NSMutableDictionary* options = [@{
        @"jp_snes_title_v1": self.japaneseTitleCheck, @"jp_snes_restoration_v1": self.japaneseRestorationCheck,
        @"pr_opera_en_v1": self.switchMusicCheck, @"pr_text_en_v1": self.switchTextCheck,
        @"pr_dash_v1": self.switchDashCheck, @(ff6::opening_movie): self.openingCheck,
        @(ff6::ending_movie): self.endingCheck
    } mutableCopy];
    for (const auto& option : advance_options)
        for (NSButton* check in self.advanceChecks)
            if (check.tag == option.bit()) options[@(option.identifier)] = check;
    self.options = options;
    self.checks = [[FFBuilderChecks alloc] init];
    if (!self.preferences) self.preferences = NSUserDefaults.standardUserDefaults;
    [self restoreSetup];

    NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Main"];
    NSMenuItem* appItem = [[NSMenuItem alloc] initWithTitle:@"FFVI Builder" action:nil keyEquivalent:@""];
    [menu addItem:appItem];
    NSMenu* appMenu = [[NSMenu alloc] initWithTitle:@"FFVI Builder"];
    NSMenuItem* about = [appMenu addItemWithTitle:@"About FFVI Builder" action:@selector(showAbout:) keyEquivalent:@""];
    about.target = self;
    NSMenuItem* sources = [appMenu addItemWithTitle:@"FFmpeg Source and License…" action:@selector(showFFmpegSources:) keyEquivalent:@""];
    sources.target = self;
    [appMenu addItem:NSMenuItem.separatorItem];
    NSMenuItem* reset = [appMenu addItemWithTitle:@"Reset Setup…" action:@selector(resetSetup:) keyEquivalent:@""];
    reset.target = self;
    [appMenu addItem:NSMenuItem.separatorItem];
    [appMenu addItemWithTitle:@"Quit FFVI Builder" action:@selector(terminate:) keyEquivalent:@"q"];
    appItem.submenu = appMenu;
    // Keep standard editing shortcuts available in native file-picker fields.
    NSMenuItem* editItem = [[NSMenuItem alloc] initWithTitle:@"Edit" action:nil keyEquivalent:@""];
    NSMenu* editMenu = [[NSMenu alloc] initWithTitle:@"Edit"];
    [editMenu addItemWithTitle:@"Cut" action:@selector(cut:) keyEquivalent:@"x"];
    [editMenu addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
    [editMenu addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
    [editMenu addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
    editItem.submenu = editMenu;
    [menu addItem:editItem];
    NSApp.mainMenu = menu;
    [self.window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
}
- (void)showAbout:(id)sender {
    (void)sender;
    NSAttributedString* credits = [[NSAttributedString alloc] initWithString:
        @"Includes FFmpeg under LGPL 2.1 or later. Complete corresponding source, licenses and rebuild instructions are included. See FFmpeg Source and License in the application menu."];
    [NSApp orderFrontStandardAboutPanelWithOptions:@{NSAboutPanelOptionCredits: credits}];
}
- (void)showFFmpegSources:(id)sender {
    (void)sender;
    NSURL* folder = [NSBundle.mainBundle.resourceURL URLByAppendingPathComponent:@"FFmpeg" isDirectory:YES];
    [NSWorkspace.sharedWorkspace openURL:folder];
}
- (BOOL)usesJapaneseRom {
    return self.japaneseTitleCheck.state == NSControlStateValueOn ||
           self.japaneseRestorationCheck.state == NSControlStateValueOn;
}
- (BOOL)usesDisc {
    return self.openingCheck.state == NSControlStateValueOn || self.endingCheck.state == NSControlStateValueOn;
}
- (BOOL)usesSwitch {
    return self.switchMusicCheck.state == NSControlStateValueOn ||
           self.switchTextCheck.state == NSControlStateValueOn ||
           self.switchDashCheck.state == NSControlStateValueOn;
}
- (std::uint8_t)advanceFlags {
    std::uint8_t flags = 0;
    for (NSButton* check in self.advanceChecks)
        if (check.state == NSControlStateValueOn)
            flags |= static_cast<std::uint8_t>(check.tag);
    return flags;
}
- (NSArray<NSString*>*)selectedFeatures {
    NSMutableArray* selected = [NSMutableArray array];
    for (NSString* key in self.options)
        if (self.options[key].state == NSControlStateValueOn) [selected addObject:key];
    return [selected sortedArrayUsingSelector:@selector(compare:)];
}
- (void)inferPreset {
    NSArray* selected = [self selectedFeatures];
    self.preset.selectedSegment = selected.count == 0 ? originalPreset :
        selected.count == self.options.count ? allPreset : customPreset;
    if (self.preset.selectedSegment == customPreset) self.customFeatures = selected;
}
- (void)presetChanged:(NSSegmentedControl*)sender {
    if (self.busy) return;
    if (sender.selectedSegment == customPreset && !self.customFeatures)
        self.customFeatures = [self selectedFeatures];
    for (NSString* key in self.options) {
        NSButton* check = self.options[key];
        const BOOL select = sender.selectedSegment == allPreset ||
            (sender.selectedSegment == customPreset && [self.customFeatures containsObject:key]);
        check.state = (select && check.enabled) ? NSControlStateValueOn : NSControlStateValueOff;
    }
    [self optionalModsChanged:sender];
}
- (void)saveSetup {
    if (self.rememberCheck.state == NSControlStateValueOn) {
        NSMutableDictionary* setup = [@{@"paths": self.paths, @"features": [self selectedFeatures],
            @"customActive": @(self.preset.selectedSegment == customPreset)} mutableCopy];
        if (self.customFeatures) setup[@"custom"] = self.customFeatures;
        [self.preferences setObject:setup forKey:@"BuildSetup.v1"];
    }
}
- (void)rememberChanged:(id)sender {
    (void)sender;
    const BOOL forget = self.rememberCheck.state != NSControlStateValueOn;
    [self.preferences setBool:forget forKey:@"ForgetBuildSetup"];
    if (forget) [self.preferences removeObjectForKey:@"BuildSetup.v1"];
    else [self saveSetup];
}
- (void)restoreSetup {
    self.rememberCheck.state = [self.preferences boolForKey:@"ForgetBuildSetup"] ?
        NSControlStateValueOff : NSControlStateValueOn;
    NSDictionary* setup = self.rememberCheck.state == NSControlStateValueOn ?
        [self.preferences dictionaryForKey:@"BuildSetup.v1"] : nil;
    [self.checks reset];
    self.paths = [NSMutableDictionary dictionary];
    NSDictionary* paths = setup[@"paths"];
    if ([paths isKindOfClass:NSDictionary.class]) {
        for (NSString* key in @[@"rom", @"folder", @"japan", @"switch", @"keys", @"disc", @"advance"]) {
            NSString* path = paths[key];
            if ([path isKindOfClass:NSString.class] && path.isAbsolutePath)
                self.paths[key] = path;
        }
    }
    NSArray* selected = setup[@"features"];
    for (NSString* key in self.options) {
        self.options[key].state = [selected isKindOfClass:NSArray.class] && [selected containsObject:key] ?
            NSControlStateValueOn : NSControlStateValueOff;
    }
    NSArray* custom = setup[@"custom"];
    self.customFeatures = nil;
    if ([custom isKindOfClass:NSArray.class]) {
        NSMutableArray* supported = [NSMutableArray array];
        for (NSString* key in self.options)
            if ([custom containsObject:key]) [supported addObject:key];
        self.customFeatures = supported;
    }
    [self inferPreset];
    if ([setup[@"customActive"] isEqual:@YES]) {
        self.preset.selectedSegment = customPreset;
        self.customFeatures = [self selectedFeatures];
    }
    [self optionalModsChanged:nil];
}
- (void)resetSetup:(id)sender {
    (void)sender;
    if (self.busy) return;
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = @"Reset the Builder setup?";
    alert.informativeText = @"Clear the selected options and file locations. Your files, games and saves stay in place.";
    [alert addButtonWithTitle:@"Reset Setup"];
    [alert addButtonWithTitle:@"Cancel"];
    if ([alert runModal] != NSAlertFirstButtonReturn) return;
    [self.preferences removeObjectForKey:@"BuildSetup.v1"];
    [self restoreSetup];
}
- (void)chooseInput:(NSString*)key title:(NSString*)title {
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    panel.title = title;
    const BOOL folder = [key isEqual:@"folder"];
    panel.canChooseFiles = !folder;
    panel.canChooseDirectories = folder;
    panel.canCreateDirectories = folder;
    if ([panel runModal] != NSModalResponseOK) return;
    self.paths[key] = panel.URL.path;
    [self saveSetup];
    [self updateReadiness];
}
- (void)chooseRom:(id)sender {
    (void)sender;
    [self chooseInput:@"rom" title:@"Choose Final Fantasy III (USA Rev 1)"];
}
- (void)chooseFolder:(id)sender {
    (void)sender;
    [self chooseInput:@"folder" title:@"Choose where to build Final Fantasy VI.app"];
}
- (void)chooseDisc:(id)sender {
    (void)sender;
    [self chooseInput:@"disc" title:@"Choose the US Anthology FFVI v1.1 disc image (.bin)"];
}
- (void)chooseAdvanceRom:(id)sender {
    (void)sender;
    [self chooseInput:@"advance" title:@"Choose Final Fantasy VI Advance (USA)"];
}
- (void)chooseSwitchInput:(NSButton*)sender {
    [self chooseInput:sender.tag == 0 ? @"switch" : @"keys" title:sender.title];
}
- (void)chooseJapaneseRom:(id)sender {
    (void)sender;
    [self chooseInput:@"japan" title:@"Choose the Japanese SNES ROM"];
}
- (void)showError:(const std::exception&)error {
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = @"Cannot rebuild this game";
    alert.informativeText = [NSString stringWithUTF8String:error.what()];
    [alert beginSheetModalForWindow:self.window completionHandler:nil];
}
- (builder::Installation)installationIn:(NSString*)folder {
    auto game = builder::inspect(fs::path(folder.fileSystemRepresentation) / builder::game_name);
    for (const auto& key : game.features)
        if (!self.options[@(key.c_str())])
            throw std::runtime_error("This installation includes an option this Builder does not recognize.");
    return game;
}
- (void)loadExisting:(NSURL*)url {
    if (![url.lastPathComponent isEqual:@(builder::game_name)])
        throw std::runtime_error("Choose Final Fantasy VI.app in its installation folder.");
    NSString* folder = url.URLByDeletingLastPathComponent.path;
    const auto game = [self installationIn:folder];
    self.paths[@"folder"] = folder;
    for (NSString* key in self.options)
        self.options[key].state = game.features.contains(key.UTF8String) ? NSControlStateValueOn : NSControlStateValueOff;
    [self inferPreset];
    [self optionalModsChanged:self.existingButton];
}
- (void)chooseExisting:(id)sender {
    (void)sender;
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    panel.title = @"Choose Final Fantasy VI.app to restore its options";
    panel.prompt = @"Load Setup";
    panel.canChooseDirectories = NO;
    panel.resolvesAliases = NO;
    if ([panel runModal] != NSModalResponseOK) return;
    try {
        [self loadExisting:panel.URL];
    } catch (const std::exception& error) {
        [self showError:error];
    }
}
- (BOOL)hasInstalledGame {
    if (!self.paths[@"folder"]) return NO;
    const auto path = fs::path(self.paths[@"folder"].fileSystemRepresentation) / builder::game_name;
    std::error_code error;
    return fs::symlink_status(path, error).type() != fs::file_type::not_found;
}
- (void)applicationDidBecomeActive:(NSNotification*)notification {
    (void)notification;
    if (self.paths) [self updateReadiness];
}
- (void)updateReadiness {
    if (self.busy) return;
    NSString* missing = nil;
    NSString* issue = nil;
    BOOL pending = NO;
    const BOOL existing = [self hasInstalledGame];
    // The callback outlives the stack frame of the input visitor.
    void (^refresh)(void) = ^{ [self updateReadiness]; };
    auto input = [&](NSString* key, NSTextField* field, NSString* empty, NSString* prompt, BOOL required) {
        NSString* path = self.paths[key];
        const BOOL folder = [key isEqual:@"folder"];
        const BOOL full = folder || [key isEqual:@"rom"] || [key isEqual:@"japan"];
        field.stringValue = path ? (full ? path : path.lastPathComponent) : empty;
        field.toolTip = path;
        field.textColor = required ? FFBuilderInk() : FFBuilderMuted();
        if (!required) return;
        if (!path) {
            if (!missing) missing = prompt;
            return;
        }
        NSString* result = nil;
        if (folder) {
            std::error_code error;
            if (!fs::is_directory(path.fileSystemRepresentation, error) ||
                access(path.fileSystemRepresentation, W_OK | X_OK) != 0)
                result = @"Choose an available, writable output folder.";
            else if (existing) {
                try {
                    (void)[self installationIn:path];
                    result = @"";
                } catch (const std::exception&) {
                    result = @"Select a valid FFVI installation or another folder.";
                }
            } else result = @"";
            if (!result.length) {
                try {
                    builder::needs_notices(path.fileSystemRepresentation, existing,
                        fs::path(NSBundle.mainBundle.resourcePath.UTF8String) / builder::notices_name);
                } catch (const std::exception& error) {
                    result = @(error.what());
                }
            }
        } else {
            const BOOL pair = [key isEqual:@"keys"] || [key isEqual:@"switch"];
            if (pair && (!self.paths[@"keys"] || !self.paths[@"switch"])) return;
            NSString* source = pair ? @"switch" : key;
            result = [self.checks resultFor:source path:self.paths[source] keys:self.paths[@"keys"]
                                    updated:refresh];
        }
        if (!result) {
            pending = YES;
            field.stringValue = [@"Checking…  " stringByAppendingString:path.lastPathComponent];
        } else if (result.length) {
            if (!issue) issue = result;
            field.stringValue = [(folder ? @"Check folder  ·  " : @"Check file  ·  ")
                stringByAppendingString:path.lastPathComponent];
            field.textColor = [NSColor colorWithSRGBRed:1 green:.74 blue:.48 alpha:1];
            field.toolTip = [NSString stringWithFormat:@"%@\n%@", result, path];
        } else if (!folder) {
            field.stringValue = [@"✓  " stringByAppendingString:field.stringValue];
        }
    };
    input(@"rom", self.romField, @"No game ROM selected", @"Choose your US game ROM.", YES);
    input(@"folder", self.outputField, @"No folder selected", @"Choose a folder or an existing game.", YES);
    input(@"japan", self.japaneseRomField, @"No Japanese ROM selected", @"Choose your Japanese SNES ROM.", [self usesJapaneseRom]);
    input(@"switch", self.switchInputFields[0], @"No Switch package selected", @"Choose your Switch base NSP.", [self usesSwitch]);
    input(@"keys", self.switchInputFields[1], @"No key file selected", @"Choose your Switch key file.", [self usesSwitch]);
    input(@"disc", self.discField, @"No PlayStation disc selected", @"Choose your PlayStation disc image.", [self usesDisc]);
    input(@"advance", self.advanceRomField, @"No US Advance ROM selected", @"Choose your US Advance ROM.", [self advanceFlags] != 0);
    if (!issue && ([self usesDisc] || self.switchMusicCheck.state == NSControlStateValueOn)) {
        try {
            if ([self usesDisc]) check_converter();
            if (self.switchMusicCheck.state == NSControlStateValueOn) check_music_decoder();
        }
        catch (const std::exception& error) { issue = @(error.what()); }
    }
    self.destinationHint.stringValue = existing ? @"Rebuild the game in this folder." : @"Save Final Fantasy VI.app here.";
    self.buildButton.attributedTitle = [[NSAttributedString alloc]
        initWithString:existing ? @"Rebuild game…" : @"Build game"
        attributes:@{NSForegroundColorAttributeName: FFBuilderInk(), NSFontAttributeName: self.buildButton.font}];
    self.buildButton.enabled = !issue && !missing && !pending;
    const auto count = [self selectedFeatures].count;
    NSString* summary = [NSString stringWithFormat:@"%lu of %lu options selected",
        static_cast<unsigned long>(count), static_cast<unsigned long>(self.options.count)];
    if (issue) self.status.stringValue = issue;
    else if (missing) self.status.stringValue = missing;
    else if (pending) self.status.stringValue = @"Checking selected files…";
    else self.status.stringValue = existing ? @"Ready to rebuild" : @"Ready to build";
    self.detail.stringValue = [summary stringByAppendingString:
        self.buildButton.enabled ? @"  ·  Inputs checked" : @"  ·  Your files stay on this Mac"];
    self.status.toolTip = self.status.stringValue;
}
- (void)optionalModsChanged:(id)sender {
    if (sender && sender != self.preset && sender != self.existingButton) {
        self.preset.selectedSegment = customPreset;
        self.customFeatures = [self selectedFeatures];
    }
    if (sender) [self saveSetup];
    self.japaneseRomButton.enabled = !self.busy &&
        [self usesJapaneseRom];
    self.japaneseRomField.textColor = self.japaneseRomButton.enabled ? FFBuilderInk() : FFBuilderMuted();
    self.discButton.enabled = !self.busy && [self usesDisc];
    self.discField.textColor = self.discButton.enabled ? FFBuilderInk() : FFBuilderMuted();
    self.advanceRomButton.enabled = !self.busy && [self advanceFlags] != 0;
    self.advanceRomField.textColor = self.advanceRomButton.enabled ? FFBuilderInk() : FFBuilderMuted();
    const BOOL useSwitch = !self.busy && [self usesSwitch];
    for (NSUInteger i = 0; i < self.switchInputButtons.count; ++i) {
        self.switchInputButtons[i].enabled = useSwitch;
        self.switchInputFields[i].textColor = useSwitch ? FFBuilderInk() : FFBuilderMuted();
    }
    [self updateReadiness];
}
- (void)setBusyControls:(BOOL)busy {
    self.busy = busy;
    self.preset.enabled = !busy;
    self.buildButton.hidden = busy;
    self.buildButton.enabled = !busy;
    self.romButton.enabled = !busy;
    self.folderButton.enabled = !busy;
    self.existingButton.enabled = !busy;
    self.rememberCheck.hidden = busy;
    self.openingCheck.enabled = !busy;
    self.endingCheck.enabled = !busy;
    self.switchMusicCheck.enabled = !busy;
    self.switchTextCheck.enabled = !busy;
    self.switchDashCheck.enabled = !busy;
    self.japaneseTitleCheck.enabled = !busy;
    self.japaneseRestorationCheck.enabled = !busy;
    for (NSButton* check in self.advanceChecks)
        check.enabled = !busy && (advance_available & check.tag) != 0;
    [self optionalModsChanged:nil];
    self.cancelButton.enabled = busy;
    self.cancelButton.hidden = !busy;
    self.progress.hidden = !busy;
    if (busy) {
        self.progress.doubleValue = 0;
        self.status.stringValue = @"Checking inputs  ·  0%";
        self.detail.stringValue = @"Preparing your build…";
    }
}
- (void)build:(id)sender {
    (void)sender;
    if (self.busy)
        return;
    [self updateReadiness];
    if (!self.buildButton.enabled) return;
    std::optional<builder::Installation> previous;
    if ([self hasInstalledGame]) {
        try {
            previous = [self installationIn:self.paths[@"folder"]];
        } catch (const std::exception& error) {
            [self showError:error];
            return;
        }
        NSMutableString* detail = [NSMutableString stringWithFormat:
            @"%@\n\nThe previous app will be kept in a dated folder beside the rebuilt game. Your saves and settings stay in place.",
            [self.paths[@"folder"] stringByAppendingPathComponent:@(builder::game_name)]];
        NSMutableArray* added = [NSMutableArray array];
        NSMutableArray* removed = [NSMutableArray array];
        BOOL oldAdvance = NO;
        for (NSString* key in [self.options.allKeys sortedArrayUsingSelector:@selector(compare:)]) {
            const BOOL was = previous->features.contains(key.UTF8String);
            const BOOL now = self.options[key].state == NSControlStateValueOn;
            if (was && [key hasPrefix:@"gba_"]) oldAdvance = YES;
            if (was != now) [(now ? added : removed) addObject:self.options[key].title];
        }
        if (added.count) [detail appendFormat:@"\n\nAdding %@.", [added componentsJoinedByString:@", "]];
        if (removed.count) [detail appendFormat:@"\n\nRemoving %@.", [removed componentsJoinedByString:@", "]];
        if (oldAdvance != ([self advanceFlags] != 0))
            [detail appendString:oldAdvance ? @"\n\nThis build will show standard saves. Your Advance saves will remain separate."
                : @"\n\nThis build will show Advance saves. Press X on Load to copy a standard save."];
        if (previous->features.contains("gba_adventures_v1") &&
            self.options[@"gba_adventures_v1"].state != NSControlStateValueOn)
            [detail appendString:@"\nSaves that require Additional adventures will need that option to load."];
        NSAlert* alert = [[NSAlert alloc] init];
        alert.messageText = @"Rebuild Final Fantasy VI?";
        alert.informativeText = detail;
        [alert addButtonWithTitle:@"Rebuild"];
        [alert addButtonWithTitle:@"Cancel"];
        if ([alert runModal] != NSAlertFirstButtonReturn) return;
    }
    const auto selected = [&](NSButton* check, NSString* key) -> fs::path {
        return check.state == NSControlStateValueOn ? self.paths[key].fileSystemRepresentation : "";
    };
    const auto japaneseRom = selected(self.japaneseTitleCheck, @"japan");
    const auto restorationRom = selected(self.japaneseRestorationCheck, @"japan");
    ff6::SwitchMusicBuildOptions switchMusic;
    switchMusic.nsp = selected(self.switchMusicCheck, @"switch");
    if ([self usesSwitch]) switchMusic.keys = self.paths[@"keys"].fileSystemRepresentation;
    const auto translation = selected(self.switchTextCheck, @"switch");
    const auto dash = selected(self.switchDashCheck, @"switch");
    ff6::DiscMovies movies;
    if ([self usesDisc]) {
        movies.disc = self.paths[@"disc"].fileSystemRepresentation;
        movies.opening = self.openingCheck.state == NSControlStateValueOn;
        movies.ending = self.endingCheck.state == NSControlStateValueOn;
    }
    AdvanceSelection advance;
    advance.flags = [self advanceFlags];
    if (advance.flags) advance.rom = self.paths[@"advance"].fileSystemRepresentation;
    const fs::path rom(self.paths[@"rom"].fileSystemRepresentation);
    const fs::path folder(self.paths[@"folder"].fileSystemRepresentation);
    cancellation_ = false;
    [self setBusyControls:YES];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
      @autoreleasepool {
          NSString* message;
          NSURL* completedGame = nil;
          try {
              auto output = build_game(
                  rom, folder, japaneseRom, restorationRom, switchMusic, translation, dash, movies, advance,
                  previous, true,
                  [&] { return self->cancellation_.load(); },
                  [self](const builder::Update& update) {
                      NSString* heading = [NSString stringWithFormat:@"%@  ·  %u%%", @(update.stage), update.percent];
                      NSString* detail = @(update.detail.c_str());
                      const unsigned percent = update.percent;
                      dispatch_async(dispatch_get_main_queue(), ^{
                        if (self->cancellation_.load()) return;
                        self.progress.doubleValue = percent;
                        self.status.stringValue = heading;
                        self.status.toolTip = heading;
                        self.detail.stringValue = detail;
                      });
                  });
              completedGame = [NSURL fileURLWithPath:[NSString stringWithUTF8String:output.c_str()]];
              message = previous ? @"Rebuilt Final Fantasy VI.app. Previous app kept." : @"Built Final Fantasy VI.app.";
          } catch (const std::exception& error) {
              message = [NSString stringWithUTF8String:error.what()];
          }
          dispatch_async(dispatch_get_main_queue(), ^{
            [self setBusyControls:NO];
            self.status.stringValue = message;
            self.status.toolTip = message;
            if (completedGame) {
                self.detail.stringValue = @"100%  ·  Final Fantasy VI.app verified and installed";
                [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[completedGame]];
            } else if (!self->cancellation_.load()) {
                NSAlert* alert = [[NSAlert alloc] init];
                alert.messageText = @"Build did not complete";
                alert.informativeText = message;
                [alert beginSheetModalForWindow:self.window completionHandler:nil];
            }
          });
      }
    });
}
- (void)cancel:(id)sender {
    (void)sender;
    cancellation_ = true;
    self.cancelButton.enabled = NO;
    self.status.stringValue = @"Cancelling…";
}
- (BOOL)windowShouldClose:(NSWindow*)sender {
    (void)sender;
    if (self.busy) {
        cancellation_ = true;
        return NO;
    }
    return YES;
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)sender {
    (void)sender;
    return YES;
}
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)sender {
    (void)sender;
    if (self.busy) {
        cancellation_ = true;
        return NSTerminateCancel;
    }
    return NSTerminateNow;
}
@end

int main(int argc, char** argv) {
    @autoreleasepool {
        // The CLI exercises exactly the same offline packaging path as the GUI.
        const bool rebuild = argc >= 4 && std::string_view(argv[1]) == "--rebuild";
        if (rebuild || (argc >= 4 && std::string_view(argv[1]) == "--build")) {
            try {
                fs::path title, restoration, translation, dash;
                ff6::DiscMovies movies;
                ff6::SwitchMusicBuildOptions switchMusic;
                AdvanceSelection advance;
                for (int i = 4; i < argc; ++i) {
                    const std::string_view flag(argv[i]);
                    const auto option = std::ranges::find(advance_options, flag, &AdvanceOption::flag);
                    if (option != std::end(advance_options)) {
                        if (advance.flags & option->bit())
                            throw std::invalid_argument("Duplicate Game Boy Advance option");
                        advance.flags |= option->bit();
                        continue;
                    }
                    if (++i == argc || !argv[i][0] || std::string_view(argv[i]).starts_with("--"))
                        throw std::invalid_argument("Missing file path for " + std::string(flag));
                    const fs::path file(argv[i]);
                    if (flag == "--gba-rom" && advance.rom.empty()) advance.rom = file;
                    else if (flag == "--japanese-title-rom" && title.empty()) title = file;
                    else if (flag == "--japanese-restoration-rom" && restoration.empty()) restoration = file;
                    else if (flag == "--switch-music-nsp" && switchMusic.nsp.empty()) switchMusic.nsp = file;
                    else if (flag == "--switch-text-nsp" && translation.empty()) translation = file;
                    else if (flag == "--switch-dash-nsp" && dash.empty()) dash = file;
                    else if (flag == "--switch-keys" && switchMusic.keys.empty()) switchMusic.keys = file;
                    else if ((flag == "--ps1-opening" && !movies.opening) ||
                             (flag == "--ps1-ending" && !movies.ending)) {
                        if (movies.enabled() && movies.disc != file)
                            throw std::invalid_argument("Select the same PlayStation disc for both movies");
                        movies.disc = file;
                        if (flag == "--ps1-opening") movies.opening = true;
                        else movies.ending = true;
                    } else throw std::invalid_argument("Unknown or duplicate optional feature flag");
                }
                std::optional<builder::Installation> previous;
                if (rebuild) previous = builder::inspect(fs::path(argv[3]) / builder::game_name);
                const auto output = build_game(
                    argv[2], argv[3], title, restoration, switchMusic, translation, dash, movies, advance,
                    previous, false, [] { return false; },
                    [](const builder::Update& update) {
                        std::cout << '[' << update.percent << "%] " << update.detail << std::endl;
                    });
                std::cout << output << '\n';
                return 0;
            } catch (const std::exception& error) {
                std::cerr << error.what() << '\n';
                return 1;
            }
        }
        if (argc != 1) {
            std::cerr << "Usage: ff6-builder (--build | --rebuild) US_ROM OUTPUT [--japanese-title-rom JP_ROM] [--japanese-restoration-rom JP_ROM] [--switch-music-nsp NSP] [--switch-text-nsp NSP] [--switch-dash-nsp NSP] [--switch-keys KEYS] [--ps1-opening BIN] [--ps1-ending BIN]";
            if (advance_available) {
                std::cerr << " [--gba-rom US_GBA";
                for (const auto& option : advance_options)
                    if (advance_available & option.bit()) std::cerr << " [" << option.flag << "]";
                std::cerr << "]";
            }
            std::cerr << '\n';
            return 1;
        }
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        BuilderDelegate* delegate = [[BuilderDelegate alloc] init];
        NSApp.delegate = delegate;
        [NSApp run];
    }
    return 0;
}
