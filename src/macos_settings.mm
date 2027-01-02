#include "macos_settings.hpp"
#include "macos_game_bundle.hpp"
#include "game_presenter.hpp"
#import <AppKit/AppKit.h>

@interface FFVISettingsController : NSWindowController
- (instancetype)initWithPresenter:(presentation::GamePresenter*)presenter;
- (void)openSettings:(id)sender;
- (void)changeSettings:(id)sender;
@end

@implementation FFVISettingsController {
    presentation::GamePresenter* presenter_;
    NSButton *curvature_, *smoothness_, *blurredMenu_, *advanced_, *reset_;
    NSPopUpButton *displayMode_, *shader_, *aspect_, *worldResolution_;
    NSView* advancedView_;
    NSTextField *heading_, *displayLabel_, *shaderLabel_, *advancedLabel_, *help_, *worldResolutionLabel_;
    NSSlider* sliders_[7];
    NSTextField* values_[7];
}
- (instancetype)initWithPresenter:(presentation::GamePresenter*)presenter {
    NSWindow* window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,480,388)
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
        backing:NSBackingStoreBuffered defer:NO];
    self=[super initWithWindow:window];
    if (self) {
        presenter_=presenter;
        window.title=@"Settings"; window.identifier=@"ffvi.settings";
        window.releasedWhenClosed=NO;
        // Keep Settings usable in the game's fullscreen Space.
        window.collectionBehavior=NSWindowCollectionBehaviorFullScreenAuxiliary;
        [window center];
        NSView* content=window.contentView;
        heading_=[NSTextField labelWithString:@"Graphics"];
        heading_.font=[NSFont boldSystemFontOfSize:14];
        displayLabel_=[NSTextField labelWithString:@"Display mode:"];
        displayMode_=[[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
        displayMode_.identifier=@"ffvi.display.mode";
        [displayMode_ setAccessibilityLabel:@"Display mode"];
        [displayMode_ addItemsWithTitles:@[@"Classic",@"Adaptive widescreen (experimental)"]];
        displayMode_.target=self; displayMode_.action=@selector(changeSettings:);
        smoothness_=[NSButton checkboxWithTitle:@"Improved Smoothness" target:self action:@selector(changeSettings:)];
        smoothness_.identifier=@"ffvi.graphics.smoothness";
        smoothness_.toolTip=@"Smooth supported animations at their original speed, in any display mode.";
        blurredMenu_=[NSButton checkboxWithTitle:@"Blurred Field Menus" target:self action:@selector(changeSettings:)];
        blurredMenu_.identifier=@"ffvi.graphics.blurred-menus";
        blurredMenu_.toolTip=@"Blur the field or world map behind the menu panels.";
        worldResolutionLabel_=[NSTextField labelWithString:@"Mode 7 resolution:"];
        worldResolution_=[[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
        worldResolution_.identifier=@"ffvi.graphics.mode7-resolution";
        [worldResolution_ setAccessibilityLabel:@"Mode 7 resolution"];
        [worldResolution_ addItemsWithTitles:@[@"Original (1×)",@"2×",@"3× (recommended)",@"4× (experimental)"]];
        worldResolution_.toolTip=@"Render supported maps and effects at higher resolution.";
        worldResolution_.target=self; worldResolution_.action=@selector(changeSettings:);
        shaderLabel_=[NSTextField labelWithString:@"CRT filter:"];
        shader_=[[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
        shader_.identifier=@"ffvi.shaders.preset";
        [shader_ setAccessibilityLabel:@"CRT filter"];
        [shader_ addItemsWithTitles:@[@"Off",@"CRT SDR",@"CRT HDR"]];
        shader_.target=self; shader_.action=@selector(changeSettings:);
        curvature_=[NSButton checkboxWithTitle:@"Curved CRT screen" target:self action:@selector(changeSettings:)];
        curvature_.identifier=@"ffvi.shaders.curvature";
        advanced_=[NSButton buttonWithTitle:@"" target:self action:@selector(toggleAdvanced:)];
        advanced_.buttonType=NSButtonTypePushOnPushOff;
        advanced_.bezelStyle=NSBezelStyleDisclosure;
        advanced_.identifier=@"ffvi.shaders.advanced";
        [advanced_ setAccessibilityLabel:@"Advanced"];
        advancedLabel_=[NSTextField labelWithString:@"Advanced"];
        help_=[NSTextField wrappingLabelWithString:@""];
        help_.identifier=@"ffvi.graphics.help";
        help_.font=[NSFont systemFontOfSize:12]; help_.textColor=NSColor.secondaryLabelColor;
        for (NSView* view in @[heading_,displayLabel_,displayMode_,shaderLabel_,shader_,curvature_,smoothness_,blurredMenu_,worldResolutionLabel_,worldResolution_,advanced_,advancedLabel_,help_]) [content addSubview:view];
        advancedView_=[[NSView alloc] initWithFrame:NSMakeRect(24,70,432,352)];
        [content addSubview:advancedView_];
        auto* label=[NSTextField labelWithString:@"Classic aspect ratio:"];
        label.frame=NSMakeRect(0,320,140,22); [advancedView_ addSubview:label];
        aspect_=[[NSPopUpButton alloc] initWithFrame:NSMakeRect(150,316,270,28) pullsDown:NO];
        [aspect_ addItemsWithTitles:@[@"8:7 — original pixels",@"4:3 — television"]];
        aspect_.identifier=@"ffvi.shaders.aspect"; [aspect_ setAccessibilityLabel:@"Classic aspect ratio"];
        aspect_.toolTip=@"Adaptive widescreen fits the scene to your window. Classic remembers this aspect ratio.";
        aspect_.target=self; aspect_.action=@selector(changeSettings:); [advancedView_ addSubview:aspect_];
        NSArray<NSString*>* names=@[@"Curvature",@"Sharpness",@"Scanlines",@"Phosphor size",@"Phosphor strength",@"Glass glow",@"Brightness"];
        NSArray<NSString*>* ids=@[@"strength",@"sharpness",@"scanlines",@"size",@"mask",@"glow",@"brightness"];
        const double minimum[]={0,0,0,.5,0,0,.5}, maximum[]={1,1,1,2,1,.15,1.5};
        for (unsigned i=0;i<7;++i) {
            const CGFloat y=280-36*i;
            auto* title=[NSTextField labelWithString:names[i]];
            title.frame=NSMakeRect(0,y,140,22); [advancedView_ addSubview:title];
            sliders_[i]=[NSSlider sliderWithValue:0 minValue:minimum[i] maxValue:maximum[i]
                target:self action:@selector(changeSettings:)];
            sliders_[i].frame=NSMakeRect(150,y,216,24);
            sliders_[i].continuous=YES;
            sliders_[i].identifier=[@"ffvi.shaders." stringByAppendingString:ids[i]];
            [sliders_[i] setAccessibilityLabel:names[i]];
            [advancedView_ addSubview:sliders_[i]];
            values_[i]=[NSTextField labelWithString:@""];
            values_[i].frame=NSMakeRect(374,y,58,22);
            values_[i].alignment=NSTextAlignmentRight;
            values_[i].font=[NSFont monospacedDigitSystemFontOfSize:12 weight:NSFontWeightRegular];
            [advancedView_ addSubview:values_[i]];
        }
        reset_=[NSButton buttonWithTitle:@"Restore Defaults" target:self action:@selector(restoreDefaults:)];
        reset_.identifier=@"ffvi.shaders.defaults";
        reset_.frame=NSMakeRect(150,14,160,28); [advancedView_ addSubview:reset_];
        [self layoutSettings];
    }
    return self;
}
- (void)layoutSettings {
    const bool expanded=advanced_.state==NSControlStateValueOn;
    const CGFloat h=expanded ? 740 : 388;
    NSRect old=self.window.frame;
    [self.window setContentSize:NSMakeSize(480,h)];
    [self.window setFrameTopLeftPoint:NSMakePoint(old.origin.x,NSMaxY(old))];
    heading_.frame=NSMakeRect(24,h-46,432,22);
    displayLabel_.frame=NSMakeRect(24,h-86,130,22);
    displayMode_.frame=NSMakeRect(162,h-90,294,28);
    shaderLabel_.frame=NSMakeRect(24,h-122,130,22);
    shader_.frame=NSMakeRect(162,h-126,294,28);
    curvature_.frame=NSMakeRect(162,h-158,294,24);
    smoothness_.frame=NSMakeRect(24,h-200,432,24);
    blurredMenu_.frame=NSMakeRect(24,h-236,432,24);
    worldResolutionLabel_.frame=NSMakeRect(24,h-270,136,22);
    worldResolution_.frame=NSMakeRect(162,h-274,294,28);
    advanced_.frame=NSMakeRect(24,h-312,18,18);
    advancedLabel_.frame=NSMakeRect(48,h-314,150,22);
    advancedView_.hidden=!expanded;
    help_.frame=NSMakeRect(24,16,432,48);
}
- (void)syncControls {
    const auto s=presenter_->settings();
    const bool unsaved = presenter_->settings_unsaved();
    help_.textColor = unsaved ? NSColor.systemRedColor : NSColor.secondaryLabelColor;
    help_.stringValue = unsaved
        ? @"Couldn’t save graphics settings. Your changes apply for this session. Change a setting to retry."
        : @"Changes apply and save automatically. Both CRT filters work in either display mode. HDR switches to SDR when needed.";
    [displayMode_ selectItemAtIndex:s.adaptive ? 1 : 0];
    [shader_ selectItemAtIndex:static_cast<NSInteger>(s.mode())];
    smoothness_.state=s.improved_smoothness ? NSControlStateValueOn : NSControlStateValueOff;
    smoothness_.enabled=YES;
    blurredMenu_.state=s.blurred_menu ? NSControlStateValueOn : NSControlStateValueOff;
    [worldResolution_ selectItemAtIndex:static_cast<NSInteger>(s.world_resolution-1U)];
    curvature_.enabled=s.enabled;
    aspect_.enabled=!s.adaptive;
    curvature_.state=s.curvature ? NSControlStateValueOn : NSControlStateValueOff;
    [aspect_ selectItemAtIndex:s.aspect_4_3 ? 1 : 0];
    const float values[]={s.curvature_strength,s.sharpness,s.scanlines,s.phosphor_size,s.phosphor_strength,s.glow,s.brightness};
    for (unsigned i=0;i<7;++i) {
        sliders_[i].doubleValue=values[i];
        sliders_[i].enabled=s.enabled && (i!=0 || s.curvature);
        values_[i].stringValue=(i==3 || i==6) ? [NSString stringWithFormat:@"%.2f×",values[i]] :
                                                         [NSString stringWithFormat:@"%.0f%%",values[i]*100];
    }
}
- (void)openSettings:(id)sender {
    (void)sender; [self syncControls]; [self showWindow:nil]; [self.window makeKeyAndOrderFront:nil];
}
- (void)toggleAdvanced:(id)sender { (void)sender; [self layoutSettings]; }
- (void)restoreDefaults:(id)sender {
    (void)sender;
    presenter_->configure(presentation::Settings{}); [self syncControls];
}
- (void)changeSettings:(id)sender {
    (void)sender;
    auto s=presenter_->settings();
    s.adaptive=displayMode_.indexOfSelectedItem==1;
    s.improved_smoothness=smoothness_.state==NSControlStateValueOn;
    s.blurred_menu=blurredMenu_.state==NSControlStateValueOn;
    s.world_resolution=static_cast<unsigned>(worldResolution_.indexOfSelectedItem)+1U;
    s.set_mode(static_cast<presentation::Mode>(shader_.indexOfSelectedItem));
    s.curvature=curvature_.state==NSControlStateValueOn; s.aspect_4_3=aspect_.indexOfSelectedItem==1;
    s.curvature_strength=sliders_[0].floatValue; s.sharpness=sliders_[1].floatValue;
    s.scanlines=sliders_[2].floatValue; s.phosphor_size=sliders_[3].floatValue;
    s.phosphor_strength=sliders_[4].floatValue; s.glow=sliders_[5].floatValue; s.brightness=sliders_[6].floatValue;
    presenter_->configure(s); [self syncControls];
}
@end

namespace presentation {
bool confirm_game_quit(bool clear_pending) {
    @autoreleasepool {
        NSAlert* alert = [[NSAlert alloc] init];
        alert.messageText = clear_pending ? @"Quit without saving clear data?" : @"Quit Final Fantasy VI?";
        alert.informativeText = clear_pending
            ? @"If you quit now, you’ll lose the clear data from your final battle. Your existing saves will stay unchanged."
            : @"You’ll lose any progress since your last save.";
        NSButton* stay = [alert addButtonWithTitle:clear_pending ? @"Continue saving" : @"Continue Playing"];
        NSButton* quit = [alert addButtonWithTitle:clear_pending ? @"Quit without saving" : @"Quit"];
        quit.hasDestructiveAction = YES;
        // AppKit sets Return on the default button when the panel becomes
        // key. Give Escape the same safe action only while this panel is up.
        id monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown
            handler:^NSEvent*(NSEvent* event) {
                if (event.window != alert.window || ![event.charactersIgnoringModifiers isEqualToString:@"\033"])
                    return event;
                if (!event.isARepeat) [stay performClick:nil];
                return nil;
            }];
        const auto result = [alert runModal];
        if (monitor) [NSEvent removeMonitor:monitor];
        return result == NSAlertSecondButtonReturn;
    }
}

namespace {
bool low_power_host() {
    return [NSBundle.mainBundle.bundleIdentifier
        isEqualToString:[NSString stringWithUTF8String:macos_game::low_power_id]];
}
NSURL* outer_bundle() {
    NSURL* url = NSBundle.mainBundle.bundleURL;
    if (low_power_host()) {
        // Contents/Helpers/Final Fantasy VI.app
        for (int i = 0; i < 3; ++i) url = url.URLByDeletingLastPathComponent;
    }
    return url;
}
} // namespace

std::filesystem::path game_resources(const std::filesystem::path& local) {
    @autoreleasepool {
        if (!low_power_host()) return local;
        return std::filesystem::path(outer_bundle().fileSystemRepresentation) / "Contents/Resources";
    }
}

bool launch_power_host() {
    @autoreleasepool {
        if (@available(macOS 14.0, *)) {
            NSProcessInfo* process = NSProcessInfo.processInfo;
            if (process.environment[@"FFVI_LAUNCH_SELECTED"]) return false;
            const bool helper = low_power_host();
            NSURL* outer = outer_bundle();
            NSURL* other = helper ? outer : [outer URLByAppendingPathComponent:
                [NSString stringWithUTF8String:macos_game::low_power_app] isDirectory:YES];
            NSString* identifier = helper ? [NSString stringWithUTF8String:macos_game::normal_id] :
                [NSString stringWithUTF8String:macos_game::low_power_id];
            if (![[NSBundle bundleWithURL:other].bundleIdentifier isEqualToString:identifier]) return false;

            // Reopening the outer app after a power change must foreground
            // the existing game, never start a second writer to its saves.
            NSWorkspace* workspace = NSWorkspace.sharedWorkspace;
            for (NSRunningApplication* app in [NSRunningApplication runningApplicationsWithBundleIdentifier:identifier]) {
                if ([app.bundleURL.URLByResolvingSymlinksInPath.path isEqual:other.URLByResolvingSymlinksInPath.path]) {
                    [app activateWithOptions:0];
                    return true;
                }
            }
            if (helper == static_cast<bool>(process.lowPowerModeEnabled)) return false;

            // Launch Services chooses Game Mode from the app it launches.
            // Replacing our own process image would keep the old identity.
            NSWorkspaceOpenConfiguration* config = [NSWorkspaceOpenConfiguration configuration];
            config.addsToRecentItems = NO;
            // Another installed build can have the same identifier.
            config.createsNewApplicationInstance = YES;
            config.environment = @{@"FFVI_LAUNCH_SELECTED": @"1"};
            __block bool done = false;
            __block bool launched = false;
            [workspace openApplicationAtURL:other configuration:config
                completionHandler:^(NSRunningApplication* running, NSError* error) {
                    dispatch_async(dispatch_get_main_queue(), ^{
                        if (error) NSLog(@"Could not switch game host: %@", error.localizedDescription);
                        launched = running != nil;
                        done = true;
                    });
                }];
            while (!done)
                [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
            return launched;
        }
        return false;
    }
}

namespace {
class MacSettings final : public SettingsWindow {
    FFVISettingsController* controller_;
    NSMenuItem* item_;
    __weak id previous_target_;
    SEL previous_action_{};
    NSString* previous_title_;
  public:
    explicit MacSettings(GamePresenter& presenter) {
        // SDL supplies Services, Hide and Quit. Replace only its disabled
        // Preferences placeholder, identified by the standard key equivalent.
        NSMenu* menu = NSApp.mainMenu.itemArray.firstObject.submenu;
        for (NSMenuItem* item in menu.itemArray) {
            if ([item.keyEquivalent isEqualToString:@","]) { item_ = item; break; }
        }
        if (!item_) return;
        previous_target_ = item_.target;
        previous_action_ = item_.action;
        previous_title_ = item_.title;
        controller_ = [[FFVISettingsController alloc] initWithPresenter:&presenter];
        item_.title = @"Settings…";
        item_.target = controller_;
        item_.action = @selector(openSettings:);
    }
    ~MacSettings() override {
        [controller_ close];
        item_.target = previous_target_;
        item_.action = previous_action_;
        if (previous_title_) item_.title = previous_title_;
    }
};
}
std::unique_ptr<SettingsWindow> make_settings_window(GamePresenter& presenter) {
    return std::make_unique<MacSettings>(presenter);
}
} // namespace presentation
