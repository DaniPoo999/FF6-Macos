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
#include <sys/stat.h>
#include <unistd.h>

namespace {
namespace fs = std::filesystem;

constexpr std::uint8_t advance_available = ff6::advance_mask;

struct AdvanceOption {
    ff6::AdvanceFeature feature;
    std::string_view flag;
    const char* title;
    const char* detail;
    constexpr std::uint8_t bit() const { return static_cast<std::uint8_t>(feature); }
};
constexpr AdvanceOption advance_options[] = {
    {ff6::AdvanceFeature::adventures, "--gba-adventures", "Additional adventures (preview)",
     "Four new Espers, the Dragons’ Den and the Soul Shrine."},
    {ff6::AdvanceFeature::bestiary, "--gba-bestiary", "Bestiary",
     "Browse monsters encountered on your journey."},
    {ff6::AdvanceFeature::music_player, "--gba-music-player", "Music Player",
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

fs::path build_game(const fs::path& rom_path, const fs::path& folder,
                    const fs::path& japanese_title_rom,
                    const fs::path& japanese_restoration_rom,
                    const ff6::SwitchMusicBuildOptions& switch_music,
                    const fs::path& translation_nsp, const fs::path& dash_nsp,
                    const ff6::DiscMovies& movies,
                    const AdvanceSelection& advance,
                    const std::function<bool()>& cancelled,
                    const std::function<void(const std::string&)>& progress) {
    const auto checkpoint = [&] {
        if (cancelled())
            throw std::runtime_error("Build cancelled; no completed output was published.");
    };
    advance.validate();
    const bool music = !switch_music.nsp.empty();
    if (music || (translation_nsp.empty() && dash_nsp.empty())) switch_music.validate();
    const auto& base = music ? switch_music.nsp : translation_nsp.empty() ? dash_nsp : translation_nsp;
    if ((!base.empty() && switch_music.keys.empty()) ||
        (!translation_nsp.empty() && translation_nsp != base) ||
        (!dash_nsp.empty() && dash_nsp != base))
        throw std::invalid_argument("Choose one Switch base NSP and key file for the selected features.");
    const auto converter = fs::path(NSBundle.mainBundle.bundlePath.UTF8String) / "Contents/Helpers/ffmpeg";
    if ((music || movies.enabled()) &&
        (!fs::is_regular_file(converter) || access(converter.c_str(), X_OK) != 0))
        throw std::runtime_error("Bundled media converter is missing. Rebuild or reinstall FFVI Builder.");
    if (!fs::is_directory(folder))
        throw std::runtime_error("Choose an existing output folder.");
    const auto destination = folder / "Final Fantasy VI.app";
    if (fs::symlink_status(destination).type() != fs::file_type::not_found)
        throw std::runtime_error("Final Fantasy VI.app already exists. Choose another folder.");
    const auto notices = folder / "FFVI Dependency Notices.txt";
    if (fs::symlink_status(notices).type() != fs::file_type::not_found)
        throw std::runtime_error("FFVI Dependency Notices.txt already exists. Choose another folder.");
    checkpoint();
    progress("Validating the supplied ROM…");
    const auto rom = ff6::validate_rom(ff6::read_file(rom_path, ff6::rom_size + 512));
    checkpoint();
    progress("Extracting verified data resources…");
    auto pack = ff6::extract(rom);
    if (!japanese_title_rom.empty()) {
        checkpoint();
        progress("Validating and extracting Japanese SNES title graphics…");
        ff6::add_japanese_title_mod(pack, ff6::read_file(japanese_title_rom, ff6::rom_size + 512));
    }
    if (!japanese_restoration_rom.empty()) {
        checkpoint();
        progress("Validating and extracting Japanese SNES original artwork…");
        ff6::add_japanese_restoration_mod(pack,
            ff6::read_file(japanese_restoration_rom, ff6::rom_size + 512));
    }
    const auto native_materials = ff6::extract_rom_materials(rom);
    checkpoint();

    // Fail before either long-running movie or audio conversion. Keep the
    // validated suffix separate until the other selected resources are ready.
    std::vector<ff6::Resource> extra;
    if (advance.flags) {
        checkpoint();
        progress("Validating and extracting Game Boy Advance features…");
        extra = ff6::extract_advance_resources(ff6::read_file(advance.rom, ff6::advance_rom_size),
                                               advance.flags);
    }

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
    ff6::build_disc_movies(movies, staging, converter, cancelled, progress);
    if (music) {
        auto opera = ff6::build_switch_music(switch_music, staging / "PixelMusic", converter,
                                            cancelled, progress);
        pack.resources.push_back({std::string(ff6::pixel_opera_resource), std::move(opera)});
    }
    if (!translation_nsp.empty()) {
        checkpoint();
        progress("Preparing Pixel Remaster English text…");
        ff6::add_switch_text(pack, translation_nsp, switch_music.keys, checkpoint);
    }
    if (!dash_nsp.empty()) {
        checkpoint();
        progress("Reading Pixel Remaster movement timings…");
        ff6::SwitchMusicPackage input(dash_nsp, switch_music.keys, checkpoint);
        pack.resources.push_back({std::string(ff6::pixel_dash_resource), input.dash_timing()});
    }
    for (auto& resource : extra)
        pack.resources.push_back(std::move(resource));
    const auto bytes = ff6::encode_pack(pack);
    ff6::verify_canonical(ff6::decode_pack(bytes));
    const auto manifest = ff6::manifest_json(pack);
    checkpoint();

    const auto staged = staging / destination.filename();
    const fs::path resources(NSBundle.mainBundle.resourcePath.UTF8String);
    progress("Assembling Final Fantasy VI.app…");
    fs::copy(resources / "GameTemplate.app", staged, fs::copy_options::recursive);
    progress("Restoring native tables from the supplied ROM…");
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
    if (music)
        fs::rename(staging / "PixelMusic", content / "PixelMusic");
    checkpoint();
    progress("Creating the game icon from the supplied ROM…");
    ff6::install_game_icon(pack, staged);
    install_low_power_host(staged);
    checkpoint();
    progress("Signing and verifying Final Fantasy VI.app…");
    NSString* app = [NSString stringWithUTF8String:staged.c_str()];
    signing_task(@[ @"--force", @"--sign", @"-", app ]);
    signing_task(@[ @"--verify", @"--deep", @"--strict", app ]);
    ff6::verify_canonical(ff6::decode_pack(ff6::read_file(content / "content.ff6pack")));
    checkpoint();

    // Publish the required notices first so a conflict can never leave
    // a game without them. Roll back only our own sidecar on a late race.
    const auto staged_notices = staging / notices.filename();
    ff6::write_new_file(staged_notices, ff6::read_file(resources / notices.filename(), 256 * 1024));
    struct stat identity{};
    if (::lstat(staged_notices.c_str(), &identity) != 0)
        throw std::system_error(errno, std::generic_category(), "Checking dependency notices");
    checkpoint();
    if (::renamex_np(staged_notices.c_str(), notices.c_str(), RENAME_EXCL) != 0)
        throw std::system_error(errno, std::generic_category(), "Publishing dependency notices");
    if (::renamex_np(staged.c_str(), destination.c_str(), RENAME_EXCL) != 0) {
        const int error = errno;
        struct stat current{};
        if (::lstat(notices.c_str(), &current) == 0 && current.st_dev == identity.st_dev &&
            current.st_ino == identity.st_ino &&
            ::renamex_np(notices.c_str(), staged_notices.c_str(), RENAME_EXCL) != 0)
            throw std::runtime_error("Game publication failed. Dependency notices remain in the output folder.");
        throw std::system_error(error, std::generic_category(), "Publishing completed game");
    }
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
@property(strong) NSButton* japaneseTitleCheck;
@property(strong) NSButton* japaneseRestorationCheck;
@property(strong) NSButton* japaneseRomButton;
@property(strong) NSTextField* japaneseRomField;
@property(copy) NSString* japaneseRomPath;
@property(strong) NSButton* openingCheck;
@property(strong) NSButton* endingCheck;
@property(strong) NSButton* discButton;
@property(strong) NSTextField* discField;
@property(strong) NSButton* switchMusicCheck;
@property(strong) NSButton* switchTextCheck;
@property(strong) NSButton* switchDashCheck;
@property(strong) NSArray<NSButton*>* switchInputButtons;
@property(strong) NSArray<NSTextField*>* switchInputFields;
@property(strong) NSMutableArray<NSString*>* switchInputPaths;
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
    FFBuilderLabel(destination, @"Save Final Fantasy VI.app here.", NSMakeRect(22,123,310,21),
                   13, NSFontWeightRegular, FFBuilderMuted());
    self.outputField = FFBuilderLabel(destination, @"No folder selected", NSMakeRect(22,80,310,24),
                                       14, NSFontWeightMedium, FFBuilderInk());
    self.outputField.lineBreakMode = NSLineBreakByTruncatingMiddle;
    self.folderButton = FFBuilderButton(destination, @"Choose folder…", @"folder", self,
                                        @selector(chooseFolder:), NSMakeRect(22,24,310,40));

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
    self.switchMusicCheck.toolTip = @"74 recordings including the opening, English Opera with synchronized lyrics, Dancing Mad and the ending. Sound effects stay on SNES audio. Requires the base NSP and your own keys. Audio conversion is included.";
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
    self.switchInputPaths = [NSMutableArray arrayWithArray:@[@"", @""]];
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
    self.status = FFBuilderLabel(actions, @"Choose your game ROM to begin.", NSMakeRect(22,72,490,23),
                                  14, NSFontWeightMedium, FFBuilderInk());
    FFBuilderLabel(actions, @"Offline builds · Your ROMs stay untouched", NSMakeRect(22,46,490,20),
                   12, NSFontWeightRegular, FFBuilderMuted());
    FFBuilderLabel(root, @"PRERELEASE", NSMakeRect(33,6,550,15),
                   9, NSFontWeightSemibold, FFBuilderMuted());
    self.buildButton = FFBuilderButton(actions, @"Build game", @"sparkles", self,
                                       @selector(build:), NSMakeRect(644,42,178,44), true);
    self.buildButton.keyEquivalent = @"\r";
    self.cancelButton = FFBuilderButton(actions, @"Cancel", nil, self,
                                        @selector(cancel:), NSMakeRect(542,47,90,34));
    self.cancelButton.keyEquivalent = @"\x1b";
    self.cancelButton.enabled = NO;
    self.cancelButton.hidden = YES;
    self.progress = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(22,19,800,4)];
    self.progress.indeterminate = YES;
    self.progress.displayedWhenStopped = NO;
    [actions addSubview:self.progress];
    self.romButton.nextKeyView = self.folderButton;
    self.folderButton.nextKeyView = self.japaneseTitleCheck;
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
    self.advanceRomButton.nextKeyView = self.buildButton;
    self.buildButton.nextKeyView = self.cancelButton;
    self.cancelButton.nextKeyView = self.romButton;
    self.window.initialFirstResponder = self.romButton;
    [self updateReadiness];

    NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Main"];
    NSMenuItem* appItem = [[NSMenuItem alloc] initWithTitle:@"FFVI Builder" action:nil keyEquivalent:@""];
    [menu addItem:appItem];
    NSMenu* appMenu = [[NSMenu alloc] initWithTitle:@"FFVI Builder"];
    NSMenuItem* about = [appMenu addItemWithTitle:@"About FFVI Builder" action:@selector(showAbout:) keyEquivalent:@""];
    about.target = self;
    NSMenuItem* sources = [appMenu addItemWithTitle:@"FFmpeg Source and License…" action:@selector(showFFmpegSources:) keyEquivalent:@""];
    sources.target = self;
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
- (void)chooseDisc:(id)sender {
    (void)sender;
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    panel.title = @"Choose the US Anthology FFVI v1.1 disc image (.bin)";
    panel.canChooseDirectories = NO;
    panel.allowsMultipleSelection = NO;
    if ([panel runModal] == NSModalResponseOK) {
        self.discField.stringValue = panel.URL.lastPathComponent;
        self.discField.toolTip = panel.URL.path;
        [self updateReadiness];
    }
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
- (void)chooseAdvanceRom:(id)sender {
    (void)sender;
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    panel.title = @"Choose Final Fantasy VI Advance (USA) for the selected features";
    panel.canChooseDirectories = NO;
    panel.allowsMultipleSelection = NO;
    if ([panel runModal] == NSModalResponseOK) {
        self.advanceRomField.stringValue = panel.URL.lastPathComponent;
        self.advanceRomField.toolTip = panel.URL.path;
        [self updateReadiness];
    }
}
- (void)updateReadiness {
    if (self.busy) return;
    NSString* hint = nil;
    if (self.romField.toolTip.length == 0) hint = @"Choose your game ROM to begin.";
    else if (self.outputField.toolTip.length == 0) hint = @"Choose where to save the game.";
    else if ([self usesJapaneseRom] && !self.japaneseRomPath.length)
        hint = @"Choose a Japanese ROM for the selected features.";
    else if ([self usesSwitch] &&
             [self.switchInputPaths containsObject:@""])
        hint = @"Choose the Switch NSP and key file below.";
    else if ([self usesDisc] && !self.discField.toolTip.length)
        hint = @"Choose a PlayStation FFVI disc image (.bin).";
    else if ([self advanceFlags] && !self.advanceRomField.toolTip.length)
        hint = @"Choose a US Final Fantasy VI Advance ROM (.gba).";
    self.buildButton.enabled = hint == nil;
    if (hint) self.status.stringValue = hint;
    else if ([self advanceFlags]) self.status.stringValue = @"Ready to build · Game Boy Advance options";
    else if ([self usesDisc]) self.status.stringValue = @"Ready to build · PlayStation movies";
    else if ([self usesSwitch]) self.status.stringValue = @"Ready to build · Pixel Remaster options";
    else if ([self usesJapaneseRom]) self.status.stringValue = @"Ready to build · Japanese SNES options";
    else self.status.stringValue = @"Ready to build · Original US game";
    self.status.toolTip = self.status.stringValue;
}
- (void)chooseRom:(id)sender {
    (void)sender;
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    panel.canChooseFiles = YES;
    panel.canChooseDirectories = NO;
    panel.allowsMultipleSelection = NO;
    if ([panel runModal] == NSModalResponseOK) {
        self.romField.stringValue = panel.URL.path;
        self.romField.toolTip = panel.URL.path;
        [self updateReadiness];
    }
}
- (void)optionalModsChanged:(id)sender {
    (void)sender;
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
- (void)chooseSwitchInput:(NSButton*)sender {
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    panel.title = sender.title;
    panel.canChooseFiles = YES;
    panel.canChooseDirectories = NO;
    panel.allowsMultipleSelection = NO;
    if ([panel runModal] == NSModalResponseOK) {
        const auto i = static_cast<NSUInteger>(sender.tag);
        self.switchInputPaths[i] = panel.URL.path;
        self.switchInputFields[i].stringValue = panel.URL.lastPathComponent;
        self.switchInputFields[i].toolTip = panel.URL.path;
        [self updateReadiness];
    }
}
- (void)chooseJapaneseRom:(id)sender {
    (void)sender;
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    panel.title = @"Choose the Japanese SNES ROM for the selected features";
    panel.canChooseFiles = YES;
    panel.canChooseDirectories = NO;
    panel.allowsMultipleSelection = NO;
    if ([panel runModal] == NSModalResponseOK) {
        self.japaneseRomPath = panel.URL.path;
        self.japaneseRomField.stringValue = self.japaneseRomPath;
        self.japaneseRomField.toolTip = self.japaneseRomPath;
        [self updateReadiness];
    }
}
- (void)chooseFolder:(id)sender {
    (void)sender;
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    panel.canChooseFiles = NO;
    panel.canChooseDirectories = YES;
    panel.canCreateDirectories = YES;
    if ([panel runModal] == NSModalResponseOK) {
        self.outputField.stringValue = panel.URL.path;
        self.outputField.toolTip = panel.URL.path;
        [self updateReadiness];
    }
}
- (void)setBusyControls:(BOOL)busy {
    self.busy = busy;
    self.buildButton.enabled = !busy;
    self.romButton.enabled = !busy;
    self.folderButton.enabled = !busy;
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
    if (busy)
        [self.progress startAnimation:nil];
    else
        [self.progress stopAnimation:nil];
}
- (void)build:(id)sender {
    (void)sender;
    if (self.busy)
        return;
    const bool useJapaneseTitle = self.japaneseTitleCheck.state == NSControlStateValueOn;
    const bool useJapaneseRestoration = self.japaneseRestorationCheck.state == NSControlStateValueOn;
    if ((useJapaneseTitle || useJapaneseRestoration) && self.japaneseRomPath.length == 0) {
        NSAlert* alert = [[NSAlert alloc] init];
        alert.messageText = @"Japanese SNES ROM required";
        alert.informativeText = @"Choose a Japanese SNES ROM, or uncheck both Japanese SNES features to build the original US game.";
        [alert beginSheetModalForWindow:self.window completionHandler:nil];
        return;
    }
    const fs::path japaneseRom(useJapaneseTitle ? self.japaneseRomPath.UTF8String : "");
    const fs::path restorationRom(useJapaneseRestoration ? self.japaneseRomPath.UTF8String : "");
    ff6::SwitchMusicBuildOptions switchMusic;
    fs::path translation, dash;
    if ([self usesSwitch]) {
        if ([self.switchInputPaths containsObject:@""]) { [self updateReadiness]; return; }
        switchMusic.keys = self.switchInputPaths[1].UTF8String;
        if (self.switchMusicCheck.state == NSControlStateValueOn)
            switchMusic.nsp = self.switchInputPaths[0].UTF8String;
        if (self.switchTextCheck.state == NSControlStateValueOn)
            translation = self.switchInputPaths[0].UTF8String;
        if (self.switchDashCheck.state == NSControlStateValueOn)
            dash = self.switchInputPaths[0].UTF8String;
    }
    ff6::DiscMovies movies;
    if ([self usesDisc]) {
        if (!self.discField.toolTip.length) { [self updateReadiness]; return; }
        movies.disc = self.discField.toolTip.UTF8String;
        movies.opening = self.openingCheck.state == NSControlStateValueOn;
        movies.ending = self.endingCheck.state == NSControlStateValueOn;
    }
    AdvanceSelection advance;
    advance.flags = [self advanceFlags];
    if (advance.flags) {
        if (!self.advanceRomField.toolTip.length) { [self updateReadiness]; return; }
        advance.rom = self.advanceRomField.toolTip.UTF8String;
    }
    const fs::path rom(self.romField.stringValue.UTF8String);
    const fs::path folder(self.outputField.stringValue.UTF8String);
    cancellation_ = false;
    [self setBusyControls:YES];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
      @autoreleasepool {
          NSString* message;
          NSURL* completedGame = nil;
          try {
              auto output = build_game(
                  rom, folder, japaneseRom, restorationRom, switchMusic, translation, dash, movies, advance,
                  [&] { return self->cancellation_.load(); },
                  [&](const std::string& text) {
                      NSString* update = [NSString stringWithUTF8String:text.c_str()];
                      dispatch_async(dispatch_get_main_queue(), ^{
                        self.status.stringValue = update;
                      });
                  });
              completedGame = [NSURL fileURLWithPath:[NSString stringWithUTF8String:output.c_str()]];
              message = @"Built Final Fantasy VI.app.";
          } catch (const std::exception& error) {
              message = [NSString stringWithUTF8String:error.what()];
          }
          dispatch_async(dispatch_get_main_queue(), ^{
            [self setBusyControls:NO];
            self.status.stringValue = message;
            self.status.toolTip = message;
            if (completedGame)
                [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[completedGame]];
            else {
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
        if (argc >= 4 && std::string_view(argv[1]) == "--build") {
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
                const auto output = build_game(
                    argv[2], argv[3], title, restoration, switchMusic, translation, dash, movies, advance,
                    [] { return false; },
                    [](const std::string& text) { std::cout << text << '\n'; });
                std::cout << output << '\n';
                return 0;
            } catch (const std::exception& error) {
                std::cerr << error.what() << '\n';
                return 1;
            }
        }
        if (argc != 1) {
            std::cerr << "Usage: ff6-builder --build US_ROM OUTPUT [--japanese-title-rom JP_ROM] [--japanese-restoration-rom JP_ROM] [--switch-music-nsp NSP] [--switch-text-nsp NSP] [--switch-dash-nsp NSP] [--switch-keys KEYS] [--ps1-opening BIN] [--ps1-ending BIN]";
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
