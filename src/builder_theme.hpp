#pragma once
#import <AppKit/AppKit.h>

// Original procedural styling. No game graphics, fonts or reference images.
NSColor* FFBuilderInk();
NSColor* FFBuilderMuted();
NSColor* FFBuilderAccent();
NSView* FFBuilderBackdrop(NSRect frame);
NSView* FFBuilderPanel(NSView* parent, NSRect frame, bool glass = false);
NSTextField* FFBuilderLabel(NSView* parent, NSString* text, NSRect frame,
                          CGFloat size, NSFontWeight weight, NSColor* color);
NSButton* FFBuilderButton(NSView* parent, NSString* title, NSString* symbol,
                         id target, SEL action, NSRect frame, bool primary = false);
void FFBuilderRule(NSView* parent, NSRect frame);
