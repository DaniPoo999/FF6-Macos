#include "ff6/advance.hpp"
#include "ff6/content.hpp"
#include "ff6/optional_mods.hpp"
#include "ff6/switch_music_build.hpp"
#include "ff6/switch_text.hpp"
#include "ff6/pixel_dash.hpp"
#include "ff6/switch_package.hpp"
#include "ps1_movies.hpp"
#include "movie_audio.hpp"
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
#include <set>
#include <stdio.h>
#include <system_error>
#include <unistd.h>
#include <vector>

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
    {ff6::AdvanceFeature::adventures, "--gba-adventures", "gba_adventures_v1", "Additional adventures · Preview",
     "Four Espers, Dragons’ Den and Soul Shrine"},
    {ff6::AdvanceFeature::bestiary, "--gba-bestiary", "gba_bestiary_v1", "Bestiary",
     "Browse the monsters you’ve encountered"},
    {ff6::AdvanceFeature::music_player, "--gba-music-player", "gba_music_player_v1", "Music Player",
     "Listen to your selected soundtrack"},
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

// A damaged movie invalidates the resource seal. Verify the original
// signature on a disposable copy with just those files reconstructed.
// Never sign this copy, run it or use it as the source for the new game.
void verify_movie_repair(const fs::path& destination, const fs::path& staging,
                         const builder::Features& damaged) {
    const auto copy = staging / "verification.app";
    const auto movies = fs::path("Contents/Resources") / ff6::movie_directory;
    std::set<fs::path> replacements;
    for (const auto& name : damaged) {
        replacements.insert(movies / name);
        replacements.insert((movies / name).replace_extension(ff6::movie_audio::extension));
    }
    fs::create_directory(copy);
    std::uintmax_t remaining = 1024U * 1024U * 1024U;
    for (const auto& entry : fs::recursive_directory_iterator(destination)) {
        const auto relative = entry.path().lexically_relative(destination);
        if (replacements.contains(relative)) continue;
        if (fs::is_directory(entry.symlink_status())) {
            fs::create_directory(copy / relative);
        } else {
            if (!fs::is_regular_file(entry.symlink_status()))
                throw std::runtime_error("Unexpected game contents. Choose a new folder.");
            const auto size = entry.file_size();
            if (size > remaining)
                throw std::runtime_error("Unexpected game contents. Choose a new folder.");
            remaining -= size;
            fs::copy_file(entry.path(), copy / relative);
        }
    }
    fs::create_directories(copy / movies);
    for (const auto& file : replacements)
        fs::copy_file(staging / ff6::movie_directory / file.filename(), copy / file);
    signing_task(@[ @"--verify", @"--deep", @"--strict", @(fs::absolute(copy).c_str()) ]);
    fs::remove_all(copy);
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
                    const fs::path& diagonal_nsp,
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
    if (music || (translation_nsp.empty() && dash_nsp.empty() && diagonal_nsp.empty()))
        switch_music.validate();
    const auto& base = music ? switch_music.nsp : !translation_nsp.empty() ? translation_nsp :
                        !dash_nsp.empty() ? dash_nsp : diagonal_nsp;
    if ((!base.empty() && switch_music.keys.empty()) ||
        (!translation_nsp.empty() && translation_nsp != base) ||
        (!dash_nsp.empty() && dash_nsp != base) ||
        (!diagonal_nsp.empty() && diagonal_nsp != base))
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
            if (!diagonal_nsp.empty()) selected.insert("pr_diagonal_v1");
            for (const auto& option : advance_options)
                if (advance.flags & option.bit()) selected.insert(option.identifier);
            if (previous->features != selected)
                throw std::runtime_error("Supply the same options as the installed game, or review changes in the Builder.");
        }
        builder::check_target(destination, *previous);
        if (previous->damaged_movies.empty()) {
            signing_task(@[ @"--verify", @"--deep", @"--strict",
                            [NSString stringWithUTF8String:fs::absolute(destination).c_str()] ]);
        } else if ((!movies.opening && previous->damaged_movies.contains(ff6::opening_movie)) ||
                   (!movies.ending && previous->damaged_movies.contains(ff6::ending_movie))) {
            throw std::runtime_error("Keep damaged movies selected for repair or build in a new folder.");
        }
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
    if (!diagonal_nsp.empty()) {
        checkpoint();
        progress(Phase::extract, "Checking Pixel Remaster diagonal movement…");
        pack.resources.push_back({std::string(ff6::pixel_diagonal_resource), package->diagonal_rules()});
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
    if (previous && !previous->damaged_movies.empty()) {
        checkpoint();
        verify_movie_repair(destination, staging, previous->damaged_movies);
    }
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
    if (movies.enabled()) {
        fs::rename(staging / ff6::movie_directory, content / ff6::movie_directory);
        fs::copy(resources / "FMV4x.mlmodelc", content / "FMV4x.mlmodelc", fs::copy_options::recursive);
    }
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

    const auto installed = builder::inspect(staged);
    if (!installed.damaged_movies.empty())
        throw std::runtime_error("The new game has incomplete PlayStation movies.");
    if (previous && !allow_option_changes && installed.features != previous->features)
        throw std::runtime_error("Supply the same options as the installed game, or review changes in the Builder.");
    checkpoint();
    progress(Phase::publish, previous ? "Keeping the previous app and installing the update…" : "Installing Final Fantasy VI.app…");
    builder::publish(staged, destination, previous, resources / builder::notices_name);
    progress(Phase::complete, previous ? "Game rebuilt. Previous app kept." : "Game built.");
    return destination;
}
} // namespace

@interface FFBuilderWindow : NSWindow
@property(nonatomic, strong) NSView* emblem;
@property(nonatomic, strong) NSView* setupRule;
@property(nonatomic, strong) NSView* footerRule;
@property(nonatomic, strong) NSTextField* brandLabel;
@property(nonatomic, strong) NSTextField* gameTitle;
@property(nonatomic, strong) NSTextField* presetLabel;
@property(nonatomic, strong) NSTextField* setupHeading;
@property(nonatomic, strong) NSTextField* optionsHeading;
@property(nonatomic, strong) NSTextField* featureCount;
@property(nonatomic, strong) NSTextField* privacyLabel;
@property(nonatomic, strong) FFBuilderPanel* setupPanel;
@property(nonatomic, strong) NSImageView* sourceIcon;
@property(nonatomic, strong) NSImageView* folderIcon;
@property(nonatomic, strong) NSTextField* sourceTitle;
@property(nonatomic, strong) NSTextField* sourceHint;
@property(nonatomic, strong) NSTextField* folderTitle;
@property(nonatomic, strong) NSButton* scrollButton;
@property(nonatomic, strong) NSScrollView* featureScroll;
@property(nonatomic, strong) NSArray<FFBuilderGroup*>* platforms;
@end
@implementation FFBuilderWindow
- (BOOL)makeFirstResponder:(NSResponder*)responder {
    if (![super makeFirstResponder:responder]) return NO;
    // On keyboard navigation reveal the platform, including its file pickers.
    // Clicking an already visible option must not move it under the pointer.
    if ([responder isKindOfClass:NSButton.class] && NSApp.currentEvent.type != NSEventTypeLeftMouseDown) {
        NSView* button = (NSButton*)responder;
        NSView* group = button.superview;
        if ([group isKindOfClass:FFBuilderGroup.class] && !NSContainsRect(group.visibleRect,button.frame))
            [group scrollRectToVisible:group.bounds];
    }
    return YES;
}
@end

@interface BuilderDelegate : NSObject <NSApplicationDelegate, NSWindowDelegate> {
    std::atomic_bool cancellation_;
}
@property(strong) FFBuilderWindow* window;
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
@property(strong) NSButton* switchDiagonalCheck;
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
    const NSRect screen = NSScreen.mainScreen.visibleFrame;
    const auto frame = NSMakeRect(0,0,std::clamp(NSWidth(screen)-36,740.,1160.),
                                     std::clamp(NSHeight(screen)-24,544.,766.));
    self.window = [[FFBuilderWindow alloc] initWithContentRect:frame
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable |
                  NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskFullSizeContentView
        backing:NSBackingStoreBuffered defer:NO];
    self.window.title = @"FFVI Builder";
    self.window.titleVisibility = NSWindowTitleHidden;
    self.window.titlebarAppearsTransparent = YES;
    self.window.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    self.window.contentMinSize = NSMakeSize(740,544);
    NSView* root = FFBuilderBackdrop(frame);
    self.window.contentView = root;
    [self.window center];
    [self.window setFrameAutosaveName:@"FFVI Builder"];
    self.window.delegate = self;
    [self createSetupIn:root];
    [self createFeaturesIn:root];
    [self createFooterIn:root];
    [self configureNavigation];
    [self layoutBuilder];
    self.window.featureScroll.contentView.postsBoundsChangedNotifications = YES;
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(scrollChanged:)
        name:NSViewBoundsDidChangeNotification object:self.window.featureScroll.contentView];

    NSMutableDictionary* options = [@{
        @"jp_snes_title_v1": self.japaneseTitleCheck, @"jp_snes_restoration_v1": self.japaneseRestorationCheck,
        @"pr_opera_en_v1": self.switchMusicCheck, @"pr_text_en_v1": self.switchTextCheck,
        @"pr_dash_v1": self.switchDashCheck, @"pr_diagonal_v1": self.switchDiagonalCheck,
        @(ff6::opening_movie): self.openingCheck,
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
- (void)createSetupIn:(NSView*)root {
    FFBuilderWindow* window = self.window;
    window.emblem = FFBuilderEmblem(root);
    window.brandLabel = FFBuilderLabel(root,@"MACOS BUILDER",11,NSFontWeightBold,FFBuilderAccent());
    window.brandLabel.attributedStringValue = [[NSAttributedString alloc] initWithString:window.brandLabel.stringValue attributes:@{
        NSKernAttributeName: @2.7, NSFontAttributeName: window.brandLabel.font, NSForegroundColorAttributeName: window.brandLabel.textColor
    }];
    window.gameTitle = FFBuilderLabel(root,@"Final Fantasy VI",34,NSFontWeightRegular,FFBuilderInk());
    if (NSFont* face = [NSFont fontWithName:@"Baskerville" size:36]) window.gameTitle.font = face;
    window.presetLabel = FFBuilderLabel(root,@"BUILD PRESET",11,NSFontWeightSemibold,FFBuilderMuted());
    self.preset = [NSSegmentedControl segmentedControlWithLabels:@[@"Original SNES", @"All Features", @"Custom"]
        trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(presetChanged:)];
    self.preset.segmentDistribution = NSSegmentDistributionFillEqually;
    self.preset.font = [NSFont systemFontOfSize:13 weight:NSFontWeightMedium];
    self.preset.selectedSegmentBezelColor = [NSColor colorWithSRGBRed:.08 green:.43 blue:.82 alpha:1];
    self.preset.accessibilityLabel = @"Build preset";
    self.preset.toolTip = @"Custom restores your last manual selection. Switching presets keeps your file locations.";
    [root addSubview:self.preset];

    window.setupHeading = FFBuilderLabel(root,@"Build setup",19,NSFontWeightSemibold,FFBuilderInk());
    window.setupPanel = [[FFBuilderPanel alloc] initWithFrame:NSZeroRect];
    window.setupPanel.tint = FFBuilderAccent();
    [root addSubview:window.setupPanel];
    window.sourceIcon = FFBuilderSymbol(window.setupPanel,@"gamecontroller",FFBuilderAccent());
    window.sourceTitle = FFBuilderLabel(window.setupPanel,@"Game source",17,NSFontWeightSemibold,FFBuilderAccent());
    window.sourceHint = FFBuilderLabel(window.setupPanel,@"Final Fantasy III · USA Rev 1",13,NSFontWeightRegular,FFBuilderMuted());
    self.romField = FFBuilderLabel(window.setupPanel,@"",13,NSFontWeightMedium,FFBuilderInk());
    self.romField.lineBreakMode = NSLineBreakByTruncatingMiddle;
    self.romButton = FFBuilderButton(window.setupPanel,@"Choose game ROM…",@"doc.badge.plus",self,@selector(chooseRom:));
    window.setupRule = FFBuilderRule(window.setupPanel);
    window.folderIcon = FFBuilderSymbol(window.setupPanel,@"folder",FFBuilderAccent());
    window.folderTitle = FFBuilderLabel(window.setupPanel,@"Destination",17,NSFontWeightSemibold,FFBuilderAccent());
    self.destinationHint = FFBuilderLabel(window.setupPanel,@"",13,NSFontWeightRegular,FFBuilderMuted());
    self.outputField = FFBuilderLabel(window.setupPanel,@"",13,NSFontWeightMedium,FFBuilderInk());
    self.outputField.lineBreakMode = NSLineBreakByTruncatingMiddle;
    self.folderButton = FFBuilderButton(window.setupPanel,@"Choose folder…",@"folder.badge.plus",self,@selector(chooseFolder:));
    self.existingButton = FFBuilderButton(window.setupPanel,@"Load existing game…",@"arrow.triangle.2.circlepath",
                                          self,@selector(chooseExisting:));
    self.existingButton.toolTip = @"Choose Final Fantasy VI.app to load its options and rebuild it.";
}
- (void)createFeaturesIn:(NSView*)root {
    FFBuilderWindow* window = self.window;
    window.optionsHeading = FFBuilderLabel(root,@"Optional features",19,NSFontWeightSemibold,FFBuilderInk());
    window.featureCount = FFBuilderLabel(root,@"",13,NSFontWeightMedium,FFBuilderMuted());
    window.scrollButton = [NSButton buttonWithTitle:@"Scroll for more" target:self action:@selector(scrollFeatures:)];
    window.scrollButton.bordered = NO;
    window.scrollButton.contentTintColor = FFBuilderAccent();
    window.scrollButton.font = [NSFont systemFontOfSize:13 weight:NSFontWeightMedium];
    window.scrollButton.imagePosition = NSImageTrailing;
    window.scrollButton.alignment = NSTextAlignmentRight;
    [root addSubview:window.scrollButton];
    window.featureScroll = [[NSScrollView alloc] initWithFrame:NSZeroRect];
    window.featureScroll.drawsBackground = NO;
    window.featureScroll.automaticallyAdjustsContentInsets = NO;
    window.featureScroll.scrollerStyle = NSScrollerStyleLegacy;
    window.featureScroll.verticalScrollElasticity = NSScrollElasticityNone;
    window.featureScroll.documentView = [[FFBuilderCanvas alloc] initWithFrame:NSZeroRect];
    window.featureScroll.accessibilityLabel = @"Optional features";
    [root addSubview:window.featureScroll];

    FFBuilderGroup* snes = [[FFBuilderGroup alloc] initWithTitle:@"Japanese SNES"
        symbol:@"paintbrush.pointed" color:FFBuilderGold()];
    self.japaneseTitleCheck = [snes addFeature:@"Final Fantasy VI title screen"
        caption:@"Orange VI logo and Magitek illustration"
        help:@"Replaces the white III splash. All game text stays in English."
        target:self action:@selector(optionalModsChanged:)];
    self.japaneseRestorationCheck = [snes addFeature:@"Restore original artwork"
        caption:@"Uncensored artwork, smoking and PUB signs"
        help:@"Restores summons, enemies, final battle artwork, smoking effects and PUB signs. Text and effects stay in English."
        target:self action:@selector(optionalModsChanged:)];
    self.japaneseRomButton = [snes addFile:@"Japanese SNES ROM" target:self action:@selector(chooseJapaneseRom:)];
    self.japaneseRomField = snes.fileFields.firstObject;

    FFBuilderGroup* ps = [[FFBuilderGroup alloc] initWithTitle:@"PlayStation"
        symbol:@"film" color:[NSColor colorWithSRGBRed:.78 green:.72 blue:1 alpha:1]];
    self.openingCheck = [ps addFeature:@"Opening movie" caption:@"Play before the title screen"
        help:@"Press A, B or Start to skip. On Mac, playback uses 4× Core ML enhancement when available." target:self action:@selector(optionalModsChanged:)];
    self.endingCheck = [ps addFeature:@"Ending movie" caption:@"Watch or replay after the original ending"
        help:@"Press A or Start at The End to watch or replay. The full original ending stays intact. On Mac, playback uses 4× Core ML enhancement when available."
        target:self action:@selector(optionalModsChanged:)];
    self.discButton = [ps addFile:@"US Anthology FFVI v1.1 disc image (.bin)" target:self action:@selector(chooseDisc:)];
    self.discField = ps.fileFields.firstObject;

    FFBuilderGroup* pr = [[FFBuilderGroup alloc] initWithTitle:@"Pixel Remaster · Switch"
        symbol:@"sparkles" color:FFBuilderAccent()];
    self.switchMusicCheck = [pr addFeature:@"Remastered music · Preview"
        caption:@"English opera vocals and SNES sound effects"
        help:@"74 original HCA recordings including the opening, English Opera with synchronized lyrics, Dancing Mad and the ending."
        target:self action:@selector(optionalModsChanged:)];
    self.switchTextCheck = [pr addFeature:@"English translation · Preview"
        caption:@"Updated dialogue, names and menus"
        help:@"Music is optional. Some edition-specific text retains the SNES wording."
        target:self action:@selector(optionalModsChanged:)];
    self.switchDashCheck = [pr addFeature:@"Dash & Sprint Shoes"
        caption:@"B or Sprint Shoes for 2× speed, both for 3×"
        help:@"Hold B (Backspace by default) or equip Sprint Shoes to dash in towns and dungeons. World travel is unchanged."
        target:self action:@selector(optionalModsChanged:)];
    self.switchDiagonalCheck = [pr addFeature:@"Diagonal movement"
        caption:@"Walk in eight directions on foot"
        help:@"Use two directions together or the left stick in towns, dungeons and on the world map. Keeps the original walking speed. Dash is optional."
        target:self action:@selector(optionalModsChanged:)];
    [pr addFile:@"Switch base game NSP" target:self action:@selector(chooseSwitchInput:)].tag = 0;
    [pr addFile:@"Switch key file (prod.keys)" target:self action:@selector(chooseSwitchInput:)].tag = 1;
    self.switchInputButtons = pr.fileButtons;
    self.switchInputFields = pr.fileFields;

    FFBuilderGroup* gba = [[FFBuilderGroup alloc] initWithTitle:@"Game Boy Advance"
        symbol:@"map" color:[NSColor colorWithSRGBRed:.47 green:.91 blue:.79 alpha:1]];
    for (const auto& option : advance_options) {
        NSButton* check = [gba addFeature:@(option.title) caption:@(option.detail) help:@(option.detail)
            target:self action:@selector(optionalModsChanged:)];
        check.tag = option.bit();
        check.enabled = (advance_available & option.bit()) != 0;
    }
    self.advanceChecks = gba.features;
    self.advanceRomButton = [gba addFile:@"US FFVI Advance ROM (.gba)" target:self action:@selector(chooseAdvanceRom:)];
    self.advanceRomField = gba.fileFields.firstObject;
    [gba addNote:@"Separate saves. Press X on Load to copy a save."];
    window.platforms = @[snes, ps, pr, gba];
    for (FFBuilderGroup* group in window.platforms) [window.featureScroll.documentView addSubview:group];
}
- (void)createFooterIn:(NSView*)root {
    self.window.footerRule = FFBuilderRule(root);
    self.rememberCheck = [NSButton checkboxWithTitle:@"Remember setup" target:self action:@selector(rememberChanged:)];
    self.rememberCheck.font = [NSFont systemFontOfSize:14 weight:NSFontWeightMedium];
    self.rememberCheck.toolTip = @"Remember options and file locations on this Mac. Uncheck to forget them.";
    [root addSubview:self.rememberCheck];
    self.window.privacyLabel = FFBuilderLabel(root,@"Files stay on this Mac",12,NSFontWeightRegular,FFBuilderMuted());
    self.status = FFBuilderLabel(root,@"",14,NSFontWeightSemibold,FFBuilderInk());
    self.detail = FFBuilderLabel(root,@"",12.5,NSFontWeightRegular,FFBuilderMuted());
    self.buildButton = FFBuilderButton(root,@"Build game",@"hammer.fill",self,@selector(build:),true);
    self.buildButton.keyEquivalent = @"\r";
    self.cancelButton = FFBuilderButton(root,@"Cancel",nil,self,@selector(cancel:));
    self.cancelButton.keyEquivalent = @"\x1b";
    self.cancelButton.enabled = NO;
    self.cancelButton.hidden = YES;
    self.progress = [[NSProgressIndicator alloc] initWithFrame:NSZeroRect];
    self.progress.indeterminate = NO;
    self.progress.minValue = 0;
    self.progress.maxValue = 100;
    self.progress.hidden = YES;
    [root addSubview:self.progress];
}
- (void)configureNavigation {
    NSView* previous = self.preset;
    for (NSView* view in @[self.romButton,self.folderButton,self.existingButton,self.window.scrollButton]) {
        previous.nextKeyView = view;
        previous = view;
    }
    for (FFBuilderGroup* group in self.window.platforms) {
        for (NSButton* control in [group.features arrayByAddingObjectsFromArray:group.fileButtons]) {
            previous.nextKeyView = control;
            previous = control;
        }
    }
    previous.nextKeyView = self.rememberCheck;
    self.rememberCheck.nextKeyView = self.buildButton;
    self.buildButton.nextKeyView = self.cancelButton;
    self.cancelButton.nextKeyView = self.preset;
    self.window.initialFirstResponder = self.romButton;
}
- (void)windowDidResize:(NSNotification*)notification {
    (void)notification;
    if (self.window.platforms) [self layoutBuilder];
}
- (void)layoutBuilder {
    FFBuilderWindow* window = self.window;
    const auto bounds = window.contentView.bounds;
    const CGFloat w = NSWidth(bounds), h = NSHeight(bounds);
    const CGFloat margin = std::max(w<1080 ? 16. : 24.,std::floor((w-1440)/2));
    const CGFloat gap = w<1080 ? 14 : 18;
    const CGFloat width = std::clamp(std::floor((w-margin*2)*.28),282.,352.);
    const CGFloat left = margin+width+gap;
    const CGFloat right = w-margin;
    const CGFloat compact = std::clamp((764-h)/96,0.,1.);
    const CGFloat top = 139-std::round(14*compact);
    const CGFloat footer = h-79+std::round(11*compact);
    const CGFloat height = footer-top-20+std::round(8*compact);
    const CGFloat header = top-77+std::round(9*compact);
    window.emblem.frame = NSMakeRect(margin-7,header-32,64,64);
    window.brandLabel.frame = NSMakeRect(margin+63,header-26,260,16);
    window.gameTitle.frame = NSMakeRect(margin+61,header-11,267,45);
    window.presetLabel.frame = NSMakeRect(right-332,header-25,330,16);
    self.preset.frame = NSMakeRect(right-337,header-6,340,35);
    window.setupHeading.frame = NSMakeRect(margin,top-34,width,26);
    window.optionsHeading.frame = NSMakeRect(left,top-34,174,26);
    window.featureCount.frame = NSMakeRect(left+172,top-30,right-left-300,20);
    window.scrollButton.frame = NSMakeRect(right-126,top-34,126,26);
    window.setupPanel.frame = NSMakeRect(margin,top,width,height);
    [self layoutSetup];
    [self layoutFeatures:NSMakeRect(left,top,right-left,height)];

    window.footerRule.frame = NSMakeRect(margin,footer,right-margin,1);
    const CGFloat center = std::floor((footer+h)/2);
    self.rememberCheck.frame = NSMakeRect(margin,center-21,width-4,23);
    window.privacyLabel.frame = NSMakeRect(margin+22,center+2,width-24,20);
    const CGFloat action = w < 890 ? 158 : 184;
    self.buildButton.frame = NSMakeRect(right-action,center-21,action,42);
    self.cancelButton.frame = self.buildButton.frame;
    const CGFloat statusX = w < 940 ? margin+175 : left;
    self.status.frame = NSMakeRect(statusX,center-21,right-action-statusX-12,22);
    self.detail.frame = NSMakeRect(statusX,center+2,NSWidth(self.status.frame),21);
    self.progress.frame = NSMakeRect(margin,center-4,statusX-margin-20,8);
}
- (void)layoutSetup {
    FFBuilderWindow* window = self.window;
    const CGFloat width = NSWidth(window.setupPanel.bounds), height = NSHeight(window.setupPanel.bounds);
    const CGFloat inset = 20;
    const CGFloat space = width-2*inset;
    const CGFloat pad = std::clamp(std::floor((height-349)/10),0.,12.);
    window.sourceIcon.frame = NSMakeRect(inset,14+pad,24,23);
    window.sourceTitle.frame = NSMakeRect(inset+30,14+pad,space-30,24);
    window.sourceHint.frame = NSMakeRect(inset-1,43+pad,space+2,20);
    self.romField.frame = NSMakeRect(inset-1,70+pad*2,space+2,20);
    self.romButton.frame = NSMakeRect(inset,97+pad*2,space,36);
    const CGFloat rule = 150+pad*3;
    window.setupRule.frame = NSMakeRect(inset,rule,space,1);
    window.folderIcon.frame = NSMakeRect(inset,rule+14+pad,24,23);
    window.folderTitle.frame = NSMakeRect(inset+30,rule+14+pad,space-30,24);
    self.destinationHint.frame = NSMakeRect(inset-1,rule+43+pad,space+2,20);
    self.outputField.frame = NSMakeRect(inset-1,rule+70+pad*2,space+2,20);
    self.folderButton.frame = NSMakeRect(inset,rule+97+pad*2,space,36);
    self.existingButton.frame = NSMakeRect(inset,rule+140+pad*2,space,36);
    window.setupPanel.landscapeHeight = height-NSMaxY(self.existingButton.frame);
}
- (void)layoutFeatures:(NSRect)frame {
    FFBuilderWindow* window = self.window;
    const CGFloat height = NSHeight(frame);
    // Keep the top visible platform anchored when reflowing into one or two columns.
    NSClipView* clip = window.featureScroll.contentView;
    const CGFloat oldY = NSMinY(clip.bounds);
    FFBuilderGroup* anchor = window.platforms.firstObject;
    for (FFBuilderGroup* group in window.platforms) {
        if (NSMinY(group.frame)>oldY) break;
        if (NSMinY(group.frame)>NSMinY(anchor.frame)) anchor = group;
    }
    const CGFloat offset = oldY-NSMinY(anchor.frame);
    constexpr CGFloat gutter = 14;
    constexpr CGFloat minCardWidth = 328;
    // Reserve room for the scrollbar at the breakpoint, even if currently
    // hidden. A change in height alone should not switch columns.
    const NSUInteger columns = NSWidth(frame) >= 2*minCardWidth+gutter+18 ? 2 : 1;
    std::vector<CGFloat> rows;
    const auto measure = [&](bool compact) {
        rows.clear();
        CGFloat extent = -gutter;
        for (NSUInteger i=0; i<window.platforms.count; i+=columns) {
            CGFloat row = 0;
            for (NSUInteger j=i; j<i+columns && j<window.platforms.count; ++j) {
                FFBuilderGroup* group = window.platforms[j];
                row = std::max(row, compact ? group.minimumHeight : group.preferredHeight);
            }
            rows.push_back(row);
            extent += row+gutter;
        }
        return extent;
    };
    CGFloat total = measure(false);
    if (columns == 2 && total > height) total = measure(true);
    window.featureScroll.frame = frame;
    window.featureScroll.hasVerticalScroller = total>height;
    [window.featureScroll tile];
    const CGFloat documentWidth = window.featureScroll.contentSize.width;
    window.featureScroll.documentView.frame = NSMakeRect(0,0,documentWidth,std::max(height,total));
    const CGFloat card = std::floor((documentWidth-(total>height ? 6 : 0)-(columns==2 ? gutter : 0)) /
                                    static_cast<CGFloat>(columns));
    CGFloat y = 0;
    for (NSUInteger i=0; i<window.platforms.count; ++i) {
        const CGFloat x = i%columns ? card+gutter : 0;
        const CGFloat row = rows[i/columns] + std::floor(std::max<CGFloat>(0,height-total) *
            (rows[i/columns]+gutter)/(total+gutter));
        window.platforms[i].frame = NSMakeRect(x,y,card,row);
        if ((i+1)%columns == 0) y += row+gutter;
    }
    [clip scrollToPoint:NSMakePoint(0,std::clamp(NSMinY(anchor.frame)+offset,0.,std::max<CGFloat>(0,total-height)))];
    [window.featureScroll reflectScrolledClipView:clip];
    [self scrollChanged:nil];
}
- (BOOL)atBottom {
    return NSMaxY(self.window.featureScroll.contentView.bounds) >= NSHeight(self.window.featureScroll.documentView.bounds)-.5;
}
- (void)scrollChanged:(NSNotification*)notification {
    FFBuilderWindow* window = self.window;
    (void)notification;
    window.scrollButton.hidden = !window.featureScroll.hasVerticalScroller;
    if (window.scrollButton.hidden) return;
    const BOOL end = [self atBottom];
    NSString* title = end ? @"Back to top" : @"Scroll for more";
    if (window.scrollButton.image && [window.scrollButton.title isEqual:title]) return;
    window.scrollButton.title = title;
    window.scrollButton.image = [NSImage imageWithSystemSymbolName:end ? @"chevron.up" : @"chevron.down"
                          accessibilityDescription:nil];
    window.scrollButton.accessibilityLabel = end ? @"Scroll to the first feature" : @"Scroll down for more features";
}
- (void)scrollFeatures:(id)sender {
    (void)sender;
    const NSRect visible = self.window.featureScroll.contentView.bounds;
    CGFloat target = 0;
    if (![self atBottom]) {
        target = NSMaxY(visible)-32;
        // Put a partially visible category at the top, unless it is already there.
        for (FFBuilderGroup* group in self.window.platforms) {
            if (NSMinY(group.frame)>NSMinY(visible)+1 && NSMinY(group.frame)<=target)
                target = NSMinY(group.frame);
        }
    }
    [self.window.featureScroll.documentView scrollPoint:NSMakePoint(0,target)];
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
           self.switchDashCheck.state == NSControlStateValueOn ||
           self.switchDiagonalCheck.state == NSControlStateValueOn;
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
    [self chooseInput:sender.tag == 0 ? @"switch" : @"keys" title:sender.toolTip];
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
    if (!game.damaged_movies.empty()) {
        NSMutableArray* names = [NSMutableArray array];
        for (const auto& key : game.damaged_movies) [names addObject:self.options[@(key.c_str())].title];
        NSAlert* alert = [[NSAlert alloc] init];
        alert.messageText = @"Some movie files are missing or damaged";
        alert.informativeText = [NSString stringWithFormat:
            @"Keep %@ selected and rebuild with the original disc image to restore playback.",
            [names componentsJoinedByString:@" and "]];
        [alert beginSheetModalForWindow:self.window completionHandler:nil];
    }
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
    unsigned missingFiles = 0;
    NSString* issue = nil;
    BOOL pending = NO;
    const BOOL existing = [self hasInstalledGame];
    // The callback outlives the stack frame of the input visitor.
    void (^refresh)(void) = ^{ [self updateReadiness]; };
    auto input = [&](NSString* key, NSTextField* field, NSString* empty, NSString* prompt, BOOL required) {
        NSString* path = self.paths[key];
        const BOOL folder = [key isEqual:@"folder"];
        field.stringValue = path ? (folder ? path : path.lastPathComponent) : empty;
        field.toolTip = path;
        field.textColor = required ? FFBuilderInk() : FFBuilderMuted();
        if (!required) return;
        if (!path) {
            if (!folder) ++missingFiles;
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
    input(@"japan", self.japaneseRomField, @"Japanese SNES ROM", @"Choose your Japanese SNES ROM.", [self usesJapaneseRom]);
    input(@"switch", self.switchInputFields[0], @"Base game (.nsp)", @"Choose your Switch base NSP.", [self usesSwitch]);
    input(@"keys", self.switchInputFields[1], @"Key file (prod.keys)", @"Choose your Switch key file.", [self usesSwitch]);
    input(@"disc", self.discField, @"US Anthology v1.1 (.bin)", @"Choose your PlayStation disc image.", [self usesDisc]);
    input(@"advance", self.advanceRomField, @"US Advance ROM (.gba)", @"Choose your US Advance ROM.", [self advanceFlags] != 0);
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
    self.window.featureCount.stringValue = [NSString stringWithFormat:@"%lu of %lu",
        static_cast<unsigned long>(count), static_cast<unsigned long>(self.options.count)];
    if (issue) self.status.stringValue = issue;
    else if (missing) self.status.stringValue = missing;
    else if (pending) self.status.stringValue = @"Checking selected files…";
    else self.status.stringValue = existing ? @"Ready to rebuild" : @"Ready to build";
    if (self.buildButton.enabled)
        self.detail.stringValue = existing ? @"Your previous app will be kept as a backup." : @"All required files checked.";
    else if (issue) self.detail.stringValue = @"Review the selected files before building.";
    else if (pending) self.detail.stringValue = @"Checking your files locally.";
    else if (count && missingFiles)
        self.detail.stringValue = [NSString stringWithFormat:missingFiles == 1 ?
            @"%u file still needed for this build." : @"%u files still needed for this build.", missingFiles];
    else self.detail.stringValue = count ? @"Your files stay in their original locations." :
                                           @"Select a feature to enable its file picker.";
    self.status.toolTip = self.status.stringValue;
}
- (void)optionalModsChanged:(id)sender {
    if (sender && sender != self.preset && sender != self.existingButton) {
        self.preset.selectedSegment = customPreset;
        self.customFeatures = [self selectedFeatures];
    }
    if (sender) [self saveSetup];
    self.japaneseRomButton.enabled = !self.busy && [self usesJapaneseRom];
    self.discButton.enabled = !self.busy && [self usesDisc];
    self.advanceRomButton.enabled = !self.busy && [self advanceFlags] != 0;
    const BOOL useSwitch = !self.busy && [self usesSwitch];
    for (NSButton* button in self.switchInputButtons) button.enabled = useSwitch;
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
    self.window.privacyLabel.hidden = busy;
    self.openingCheck.enabled = !busy;
    self.endingCheck.enabled = !busy;
    self.switchMusicCheck.enabled = !busy;
    self.switchTextCheck.enabled = !busy;
    self.switchDashCheck.enabled = !busy;
    self.switchDiagonalCheck.enabled = !busy;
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
        for (const auto& key : previous->damaged_movies)
            if (self.options[@(key.c_str())].state == NSControlStateValueOn)
                [detail appendFormat:@"\n\nRepairing %@.", self.options[@(key.c_str())].title];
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
    const auto diagonal = selected(self.switchDiagonalCheck, @"switch");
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
                  rom, folder, japaneseRom, restorationRom, switchMusic, translation, dash, diagonal, movies, advance,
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
                fs::path title, restoration, translation, dash, diagonal;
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
                    else if (flag == "--switch-diagonal-nsp" && diagonal.empty()) diagonal = file;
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
                if (previous)
                    for (const auto& file : previous->damaged_movies)
                        std::cerr << file << " needs repair. Rebuild with the original disc image.\n";
                const auto output = build_game(
                    argv[2], argv[3], title, restoration, switchMusic, translation, dash, diagonal, movies, advance,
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
            std::cerr << "Usage: ff6-builder (--build | --rebuild) US_ROM OUTPUT [--japanese-title-rom JP_ROM] [--japanese-restoration-rom JP_ROM] [--switch-music-nsp NSP] [--switch-text-nsp NSP] [--switch-dash-nsp NSP] [--switch-diagonal-nsp NSP] [--switch-keys KEYS] [--ps1-opening BIN] [--ps1-ending BIN]";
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
