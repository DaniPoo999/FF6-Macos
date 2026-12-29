#pragma once
#import <AppKit/AppKit.h>

// Native controls and original vector artwork. Coordinates run from the top left.
NSColor* FFBuilderInk();
NSColor* FFBuilderMuted();
NSColor* FFBuilderAccent();
NSColor* FFBuilderGold();

@interface FFBuilderCanvas : NSView
@end

@interface FFBuilderPanel : FFBuilderCanvas
@property(strong) NSColor* tint;
@property(nonatomic) CGFloat landscapeHeight;
@end

NSView* FFBuilderBackdrop(NSRect frame);
NSView* FFBuilderEmblem(NSView* parent);
NSTextField* FFBuilderLabel(NSView* parent, NSString* text, CGFloat size,
                            NSFontWeight weight, NSColor* color);
NSButton* FFBuilderButton(NSView* parent, NSString* title, NSString* symbol,
                          id target, SEL action, bool primary = false);
NSView* FFBuilderRule(NSView* parent);
NSImageView* FFBuilderSymbol(NSView* parent, NSString* symbol, NSColor* color);

// A platform owns its options and the file pickers that those options share.
@interface FFBuilderGroup : FFBuilderPanel
- (instancetype)initWithTitle:(NSString*)title symbol:(NSString*)symbol color:(NSColor*)color;
- (NSButton*)addFeature:(NSString*)title caption:(NSString*)caption help:(NSString*)help
                 target:(id)target action:(SEL)action;
- (NSButton*)addFile:(NSString*)name target:(id)target action:(SEL)action;
- (void)addNote:(NSString*)text;
@property(readonly) NSArray<NSButton*>* features;
@property(readonly) NSArray<NSButton*>* fileButtons;
@property(readonly) NSArray<NSTextField*>* fileFields;
@property(readonly) CGFloat minimumHeight;
@property(readonly) CGFloat preferredHeight;
@end
