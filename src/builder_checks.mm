#import "builder_checks.hpp"
#include "builder_inputs.hpp"
#include "ps1_movies.hpp"
#include <sys/stat.h>

namespace {
NSArray* fingerprint(NSString* path) {
    struct stat s{};
    if (!path.length || ::stat(path.fileSystemRepresentation, &s) || !S_ISREG(s.st_mode) ||
        ::access(path.fileSystemRepresentation, R_OK) != 0)
        return nil;
    return @[path, @(s.st_dev), @(s.st_ino), @(s.st_size), @(s.st_mtimespec.tv_sec),
             @(s.st_mtimespec.tv_nsec), @(s.st_ctimespec.tv_sec), @(s.st_ctimespec.tv_nsec)];
}

NSString* validate(NSString* key, NSString* path, NSString* keys) {
    try {
        const std::filesystem::path file(path.fileSystemRepresentation);
        if ([key isEqual:@"rom"]) builder::read_us(file);
        else if ([key isEqual:@"japan"]) builder::read_cartridge(file, true);
        else if ([key isEqual:@"advance"]) builder::read_cartridge(file, false);
        else if ([key isEqual:@"disc"]) ff6::read_movie_disc(file);
        else if ([key isEqual:@"switch"]) builder::open_switch(file, keys.fileSystemRepresentation);
        else return @"Unknown input.";
        return @"";
    } catch (const std::exception& error) {
        NSString* message = [NSString stringWithUTF8String:error.what()];
        return message.length ? message : @"Could not check the selected input.";
    }
}
} // namespace

@implementation FFBuilderChecks {
    NSOperationQueue* queue_;
    NSMutableDictionary<NSString*, NSArray*>* stamps_;
    NSMutableDictionary<NSString*, NSString*>* results_;
}
- (instancetype)init {
    if ((self = [super init])) {
        queue_ = [[NSOperationQueue alloc] init];
        queue_.maxConcurrentOperationCount = 1;
        queue_.qualityOfService = NSQualityOfServiceUserInitiated;
        stamps_ = [NSMutableDictionary dictionary];
        results_ = [NSMutableDictionary dictionary];
    }
    return self;
}
- (void)reset {
    [queue_ cancelAllOperations];
    [stamps_ removeAllObjects];
    [results_ removeAllObjects];
}
- (NSString*)resultFor:(NSString*)key path:(NSString*)path keys:(NSString*)keys
               updated:(void (^)(void))updated {
    NSArray* file = fingerprint(path);
    NSArray* other = [key isEqual:@"switch"] ? fingerprint(keys) : @[];
    if (!file) return [NSString stringWithFormat:@"Cannot read %@. Reconnect the drive or choose another file.",
                        path.lastPathComponent];
    if (!other) return @"Choose a readable Switch key file.";
    NSArray* stamp = @[file, other];
    if ([stamps_[key] isEqual:stamp]) return results_[key];
    stamps_[key] = stamp;
    [results_ removeObjectForKey:key];
    [queue_ addOperationWithBlock:^{
        @autoreleasepool {
            NSString* result = validate(key, path, keys);
            dispatch_async(dispatch_get_main_queue(), ^{
                // Pointer identity also rejects A → B → A and reset races.
                if (self->stamps_[key] != stamp) return;
                self->results_[key] = result;
                updated();
            });
        }
    }];
    return nil;
}
@end
