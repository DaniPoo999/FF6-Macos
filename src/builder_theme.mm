#import "builder_theme.hpp"
#include <initializer_list>

namespace {
NSColor* color(CGFloat r, CGFloat g, CGFloat b, CGFloat a = 1) {
    return [NSColor colorWithSRGBRed:r green:g blue:b alpha:a];
}
void polygon(std::initializer_list<NSPoint> points, NSColor* fill) {
    NSBezierPath* path = [NSBezierPath bezierPath];
    bool first = true;
    for (auto point : points) {
        if (first) [path moveToPoint:point];
        else [path lineToPoint:point];
        first = false;
    }
    [path closePath];
    [fill setFill];
    [path fill];
}
}
NSColor* FFBuilderInk() { return color(.94, .97, 1); }
NSColor* FFBuilderMuted() { return color(.67, .77, .91); }
NSColor* FFBuilderAccent() { return color(.43, .91, 1); }

@interface FFBuilderBackdropView : NSView
@end
@implementation FFBuilderBackdropView
- (BOOL)isOpaque { return YES; }
- (void)drawRect:(NSRect)dirty {
    (void)dirty;
    NSRect b = self.bounds;
    [[[NSGradient alloc] initWithStartingColor:color(.025, .045, .12)
                                 endingColor:color(.08, .19, .39)] drawInRect:b angle:72];
    // Fine geometric accents echo menu dividers without copying a game asset.
    [color(.30, .65, .95, .09) setStroke];
    for (unsigned i = 0; i < 6; ++i) {
        NSBezierPath* line = [NSBezierPath bezierPath];
        [line moveToPoint:NSMakePoint(b.size.width - 275 + i * 36, b.size.height)];
        [line lineToPoint:NSMakePoint(b.size.width, b.size.height - 185 + i * 24)];
        line.lineWidth = .5;
        [line stroke];
    }
    // A small original faceted crystal, entirely drawn with native paths.
    CGFloat x = b.size.width - 98, y = b.size.height - 85;
    polygon({{x,y+39},{x-23,y+8},{x,y-38}}, color(.22,.62,.86,.75));
    polygon({{x,y+39},{x+23,y+8},{x,y-38}}, color(.43,.88,1,.85));
    polygon({{x,y+39},{x-8,y+7},{x,y-38},{x+8,y+7}}, color(.77,.95,1,.9));
    [color(.6,.9,1,.35) setStroke];
    NSBezierPath* glint = [NSBezierPath bezierPath];
    [glint moveToPoint:NSMakePoint(x-47,y+12)];
    [glint lineToPoint:NSMakePoint(x+47,y+12)];
    glint.lineWidth = .5;
    [glint stroke];
}
@end

@interface FFBuilderPanelView : NSView
@end
@implementation FFBuilderPanelView
- (void)drawRect:(NSRect)dirty {
    (void)dirty;
    NSRect b = NSInsetRect(self.bounds, 1.5, 1.5);
    NSBezierPath* edge = [NSBezierPath bezierPathWithRoundedRect:b xRadius:12 yRadius:12];
    [[[NSGradient alloc] initWithStartingColor:color(.035,.075,.22)
                                 endingColor:color(.13,.25,.52)] drawInBezierPath:edge angle:90];
    // A restrained double edge recalls the silver frames of the classic menus.
    [color(.72,.83,.97,.74) setStroke];
    edge.lineWidth = 1;
    [edge stroke];
    NSBezierPath* inner = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(b,2,2)
                                                        xRadius:10 yRadius:10];
    [color(.46,.67,.91,.20) setStroke];
    inner.lineWidth = .5;
    [inner stroke];
}
@end

NSView* FFBuilderBackdrop(NSRect frame) {
    return [[FFBuilderBackdropView alloc] initWithFrame:frame];
}
NSView* FFBuilderPanel(NSView* parent, NSRect frame, bool glass) {
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000
    if (@available(macOS 26.0, *)) {
        if (glass && !NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceTransparency) {
            NSGlassEffectView* effect = [[NSGlassEffectView alloc] initWithFrame:frame];
            effect.cornerRadius = 16;
            effect.tintColor = color(.07,.22,.46,.6);
            NSView* content = [[NSView alloc] initWithFrame:NSMakeRect(0,0,frame.size.width,frame.size.height)];
            effect.contentView = content;
            [parent addSubview:effect];
            return content;
        }
    }
#else
    (void)glass;
#endif
    NSView* panel = [[FFBuilderPanelView alloc] initWithFrame:frame];
    [parent addSubview:panel];
    return panel;
}
NSTextField* FFBuilderLabel(NSView* parent, NSString* text, NSRect frame,
                          CGFloat size, NSFontWeight weight, NSColor* ink) {
    NSTextField* field = [NSTextField labelWithString:text];
    field.frame = frame;
    field.font = [NSFont systemFontOfSize:size weight:weight];
    field.textColor = ink;
    field.lineBreakMode = NSLineBreakByTruncatingTail;
    [parent addSubview:field];
    return field;
}
NSButton* FFBuilderButton(NSView* parent, NSString* title, NSString* symbol,
                         id target, SEL action, NSRect frame, bool primary) {
    NSButton* button = [NSButton buttonWithTitle:title target:target action:action];
    button.frame = frame;
    button.bezelStyle = NSBezelStyleRounded;
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000
    if (@available(macOS 26.0, *)) button.bezelStyle = NSBezelStyleGlass;
#endif
    button.font = [NSFont systemFontOfSize:14 weight:NSFontWeightSemibold];
    button.contentTintColor = FFBuilderInk();
    button.bezelColor = primary ? color(.05,.42,.78) : color(.14,.28,.49);
    // Glass can infer dark text from a tinted bezel. Keep explicit light ink
    // against our dark panels; AppKit still handles disabled/focus states.
    button.attributedTitle = [[NSAttributedString alloc] initWithString:title attributes:@{
        NSForegroundColorAttributeName: FFBuilderInk(), NSFontAttributeName: button.font
    }];
    if (symbol.length) {
        NSImage* image = [NSImage imageWithSystemSymbolName:symbol accessibilityDescription:nil];
        button.image = [image imageWithSymbolConfiguration:
            [NSImageSymbolConfiguration configurationWithPaletteColors:@[FFBuilderInk()]]];
        button.imagePosition = NSImageLeading;
    }
    [parent addSubview:button];
    return button;
}
void FFBuilderRule(NSView* parent, NSRect frame) {
    NSBox* rule = [[NSBox alloc] initWithFrame:frame];
    rule.boxType = NSBoxSeparator;
    [parent addSubview:rule];
}
