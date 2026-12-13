#include "game_power.hpp"
#import <AppKit/AppKit.h>
#include <atomic>

namespace {
enum : unsigned { systemSleep = 1, displaySleep = 2, wakePending = 4 };
}
@interface FFVIWorkspacePower : NSObject
- (PowerChange)poll;
@end

@implementation FFVIWorkspacePower {
    std::atomic<unsigned> flags_;
}
- (instancetype)init {
    self = [super init];
    if (self) {
        auto* center = NSWorkspace.sharedWorkspace.notificationCenter;
        for (NSString* name in @[NSWorkspaceWillSleepNotification, NSWorkspaceDidWakeNotification,
                                 NSWorkspaceScreensDidSleepNotification, NSWorkspaceScreensDidWakeNotification])
            [center addObserver:self selector:@selector(powerChanged:) name:name object:nil];
    }
    return self;
}
- (void)dealloc {
    [NSWorkspace.sharedWorkspace.notificationCenter removeObserver:self];
}
- (void)powerChanged:(NSNotification*)notification {
    NSString* name = notification.name;
    if ([name isEqualToString:NSWorkspaceWillSleepNotification])
        flags_.fetch_or(systemSleep);
    else if ([name isEqualToString:NSWorkspaceScreensDidSleepNotification])
        flags_.fetch_or(displaySleep);
    else {
        const unsigned bit = [name isEqualToString:NSWorkspaceDidWakeNotification]
            ? systemSleep : displaySleep;
        // Publish the reset before admitting a new frame on the game thread.
        flags_.fetch_or(wakePending);
        flags_.fetch_and(~bit);
    }
}
- (PowerChange)poll {
    const auto flags = flags_.fetch_and(~wakePending);
    return {(flags & (systemSleep | displaySleep)) != 0, (flags & wakePending) != 0};
}
@end

namespace {
class WorkspaceMonitor final : public PowerMonitor {
    FFVIWorkspacePower* observer_ = [[FFVIWorkspacePower alloc] init];
  public:
    PowerChange poll() override { return [observer_ poll]; }
};
}
std::unique_ptr<PowerMonitor> make_power_monitor() {
    return std::make_unique<WorkspaceMonitor>();
}
