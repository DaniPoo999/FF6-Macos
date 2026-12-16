#pragma once
#import <Foundation/Foundation.h>

// Main-thread interface to serial background validation. The cache holds
// file metadata and messages only. The build always validates its own reads.
@interface FFBuilderChecks : NSObject
// Returns nil while checking, an empty string on success or a diagnostic.
- (NSString*)resultFor:(NSString*)key path:(NSString*)path keys:(NSString*)keys
               updated:(void (^)(void))updated;
- (void)reset;
@end
