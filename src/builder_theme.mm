#import "builder_theme.hpp"
#import <QuartzCore/QuartzCore.h>
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <vector>

namespace {
NSColor* color(CGFloat r, CGFloat g, CGFloat b, CGFloat a = 1) {
    return [NSColor colorWithSRGBRed:r green:g blue:b alpha:a];
}
void polygon(std::initializer_list<NSPoint> points, NSColor* fill) {
    NSBezierPath* path = [NSBezierPath bezierPath];
    [path moveToPoint:*points.begin()];
    for (auto point : points) [path lineToPoint:point];
    [path closePath];
    [fill setFill];
    [path fill];
}
void glow(NSPoint center, CGFloat radius, NSColor* tint) {
    [[[NSGradient alloc] initWithStartingColor:tint endingColor:[tint colorWithAlphaComponent:0]]
        drawFromCenter:center radius:0 toCenter:center radius:radius options:0];
}
void sparkle(CGFloat x, CGFloat y, CGFloat r, NSColor* tint) {
    const auto d = r * .15;
    polygon({{x,y-r}, {x+d,y-d}, {x+r,y}, {x+d,y+d}, {x,y+r}, {x-d,y+d},
             {x-r,y}, {x-d,y-d}}, tint);
}
// Layered ridgelines at the foot of the setup pane. The panel clips the artwork.
void landscape(NSRect sky) {
    const CGFloat x = NSWidth(sky), h = NSHeight(sky), bottom = NSMaxY(sky);
    [NSGraphicsContext saveGraphicsState];
    NSRectClip(sky);
    auto point = [=](CGFloat u, CGFloat v) { return NSMakePoint(u*x, bottom-h*v); };
    glow(point(.69,.31), std::min(h*.69,x*.52), color(.09,.60,1,.62));
    const CGFloat moon = std::min(h*.114, x*.075);
    const auto center = point(.69,.52);
    glow(center,moon*2.7,color(.52,.91,1,.52));
    [color(.76,.94,1,.9) setFill];
    [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(center.x-moon,center.y-moon,moon*2,moon*2)] fill];
    for (int i=1; i<=9; ++i) {
        CGFloat u = .34 + i%3*.15, v = .25 + i*.027;
        polygon({point(u,v),point(u+.36,v),point(u+.17,v+.016)}, color(.63,.91,1,.21));
    }
    polygon({point(0,0),point(0,.45),point(.17,.61),point(.33,.31),point(.38,.37),
             point(.47,.27),point(.55,.35),point(.65,.29),point(.81,.46),point(.85,.42),
             point(.96,.61),point(1,.54),point(1,0)}, color(.105,.32,.55));
    polygon({point(.17,.61),point(.33,.31),point(.24,.39),point(.255,.34)},color(.22,.51,.73));
    polygon({point(.96,.61),point(.85,.42),point(.90,.46)},color(.26,.55,.72));
    polygon({point(0,0),point(0,.42),point(.1,.34),point(.15,.37),point(.24,.28),point(.4,.30),
             point(.57,.14),point(.78,.28),point(.88,.4),point(.93,.36),point(1,.48),point(1,0)},color(.07,.20,.40));
    // Spires and lit windows of a distant keep.
    NSColor* stone = color(.032,.096,.226);
    for (const auto& [u,v] : {NSPoint{.29,.34}, {.335,.46}, {.374,.38}, {.405,.55}, {.448,.36}, {.474,.31}}) {
        polygon({point(u-.014,.10),point(u-.014,v),point(u-.022,v),point(u,v+(v-.2)*.49),
                 point(u+.022,v),point(u+.014,v),point(u+.014,.10)},stone);
        [color(.97,.84,.52,.9) setFill];
        const auto light = point(u+.004,v-.025);
        NSRectFill(NSMakeRect(light.x,light.y,1.3,2.4));
    }
    polygon({point(0,0),point(0,.31),point(.19,.13),point(.29,.2),point(.32,.3),
             point(.41,.28),point(.44,.24),point(.50,.22),point(.56,.08),point(.7,.12),
             point(.8,.19),point(1,.32),point(1,0)},stone);
    [NSGraphicsContext restoreGraphicsState];
}
} // namespace

NSColor* FFBuilderInk() { return color(.95, .975, 1); }
NSColor* FFBuilderMuted() { return color(.69, .78, .91); }
NSColor* FFBuilderAccent() { return color(.46, .88, 1); }
NSColor* FFBuilderGold() { return color(1, .84, .55); }

@implementation FFBuilderCanvas
- (BOOL)isFlipped { return YES; }
@end

// One high resolution, faceted ice texture for the entire particle system.
namespace {
NSImage* iceCrystal() {
    return [NSImage imageWithSize:NSMakeSize(48,48) flipped:NO drawingHandler:^BOOL(NSRect) {
        glow({24,24},24,color(.26,.77,1,.46));
        polygon({{24,4},{11,23},{23,28},{28,18}},color(.30,.73,1));
        polygon({{24,4},{28,18},{37,26}},color(.68,.92,1));
        polygon({{11,23},{24,44},{23,28}},color(.76,.97,1));
        polygon({{24,44},{37,26},{28,18},{23,28}},NSColor.whiteColor);
        return YES;
    }];
}
CGFloat sample(CGFloat low, CGFloat high) {
    return low+(high-low)*arc4random_uniform(65536)/65536.;
}

// Pick each particle's velocity independently over a full circle. Each
// lifetime ends at zero opacity, so restarting a trajectory is invisible.
void animateIce(CALayer* flake, CGFloat distance) {
    const double duration = sample(6,12);
    const auto angle = sample(0,2*std::numbers::pi);
    const CGFloat dx = distance*std::cos(angle), dy = distance*std::sin(angle);
    CABasicAnimation* drift = [CABasicAnimation animationWithKeyPath:@"position"];
    drift.additive = YES;
    drift.fromValue = [NSValue valueWithPoint:NSMakePoint(-dx*.5,-dy*.5)];
    drift.toValue = [NSValue valueWithPoint:NSMakePoint(dx*.5,dy*.5)];
    CABasicAnimation* turn = [CABasicAnimation animationWithKeyPath:@"transform.rotation.z"];
    const auto tilt = sample(0,2*std::numbers::pi);
    turn.fromValue = @(tilt);
    turn.toValue = @(tilt + (arc4random_uniform(2) ? 1 : -1)*sample(2.4,6.2));
    CAKeyframeAnimation* glint = [CAKeyframeAnimation animationWithKeyPath:@"opacity"];
    const auto flash = sample(.31,.67);
    glint.keyTimes = @[@0,@.15,@(flash-.06),@(flash),@(flash+.08),@.85,@1];
    glint.values = @[@0,@.38,@.21,@(sample(.68,1)),@.28,@.45,@0];
    drift.duration = turn.duration = glint.duration = duration;
    CAAnimationGroup* cycle = [CAAnimationGroup animation];
    cycle.animations = @[drift,turn,glint];
    cycle.duration = duration;
    cycle.repeatCount = HUGE_VALF;
    cycle.timeOffset = sample(0,duration);
    [flake addAnimation:cycle forKey:@"ice"];
}
} // namespace

// Core Animation composites the dust independently of the controls. No
// window redraws, main-thread timers or changes to the game renderer.
@interface FFBuilderDust : FFBuilderCanvas
- (instancetype)initWithFrame:(NSRect)frame overLandscape:(BOOL)landscape;
@end

@implementation FFBuilderDust {
    CALayer* sky_;
    CAGradientLayer* contrast_;
    std::vector<CGPoint> origins_;
}
- (instancetype)initWithFrame:(NSRect)frame overLandscape:(BOOL)landscape {
    if ((self = [super initWithFrame:frame])) {
        self.wantsLayer = YES;
        self.layer.masksToBounds = YES;
        sky_ = [CALayer layer];
        sky_.speed = 0;
        [self.layer addSublayer:sky_];
        if (!landscape) {
            // Subdue particles behind the title and preset, leaving open sky bright.
            contrast_ = [CAGradientLayer layer];
            contrast_.startPoint = CGPointMake(0,.5);
            contrast_.endPoint = CGPointMake(1,.5);
            id dim = (__bridge id)color(1,1,1,.28).CGColor;
            id opaque = (__bridge id)NSColor.whiteColor.CGColor;
            contrast_.colors = @[dim,dim,opaque,opaque,dim,dim];
            CAGradientLayer* top = [CAGradientLayer layer];
            top.colors = @[opaque,opaque,(__bridge id)NSColor.clearColor.CGColor];
            top.locations = @[@0,@.4,@1];
            [contrast_ addSublayer:top];
            sky_.mask = contrast_;
        }
        NSImage* crystal = iceCrystal();
        id texture = (__bridge id)[crystal CGImageForProposedRect:nil context:nil hints:nil];
        const int count = landscape ? 36 : 168;
        for (int i=0; i<count; ++i) {
            const CGFloat depth = std::pow(sample(0,1),2);
            const CGFloat side = (landscape ? .82 : 1.) * (2.4 + depth*6.5);
            CALayer* flake = [CALayer layer];
            flake.bounds = CGRectMake(0,0,side,side);
            flake.contents = texture;
            flake.minificationFilter = kCAFilterTrilinear;
            [sky_ addSublayer:flake];
            origins_.push_back({sample(0,1),sample(0,1)});
            animateIce(flake,(landscape ? .55 : 1.) * (sample(28,66)+depth*54));
        }
        [NSWorkspace.sharedWorkspace.notificationCenter addObserver:self selector:@selector(updateMotion:)
            name:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification object:nil];
    }
    return self;
}
- (void)setHidden:(BOOL)hidden {
    [super setHidden:hidden];
    [self updateMotion:nil];
}
- (NSView*)hitTest:(NSPoint)point {
    (void)point;
    return nil;
}
- (void)layout {
    [super layout];
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    sky_.frame = self.bounds;
    const CGFloat w = NSWidth(self.bounds), h = NSHeight(self.bounds);
    if (contrast_ && w>0) {
        const CGFloat inset = std::min<CGFloat>(.45,340/w);
        const CGFloat fade = std::min<CGFloat>(.5,inset+60/w);
        contrast_.frame = self.bounds;
        contrast_.sublayers.firstObject.frame = CGRectMake(0,0,w,36);
        contrast_.locations = @[@0,@(inset),@(fade),@(1-fade),@(1-inset),@1];
    }
    std::size_t i = 0;
    for (CALayer* flake in sky_.sublayers) {
        const auto origin = origins_[i++];
        flake.position = CGPointMake(origin.x*w,origin.y*h);
    }
    [CATransaction commit];
}
- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    NSNotificationCenter* center = NSNotificationCenter.defaultCenter;
    [center removeObserver:self name:NSWindowDidChangeOcclusionStateNotification object:nil];
    if (self.window) [center addObserver:self selector:@selector(updateMotion:)
        name:NSWindowDidChangeOcclusionStateNotification object:self.window];
    [self updateMotion:nil];
}
- (void)updateMotion:(NSNotification*)notification {
    (void)notification;
    const BOOL visible = (self.window.occlusionState & NSWindowOcclusionStateVisible) != 0;
    const BOOL animate = visible && !self.hidden && !NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
    if (animate == (sky_.speed != 0)) return;
    // Freeze the local layer clock so resuming never jumps to a new phase.
    const auto now = [self.layer convertTime:CACurrentMediaTime() fromLayer:nil];
    const auto elapsed = [sky_ convertTime:now fromLayer:self.layer];
    sky_.speed = animate ? 1 : 0;
    sky_.beginTime = animate ? now : 0;
    sky_.timeOffset = elapsed;
}
@end

@interface FFBuilderBackdropView : FFBuilderCanvas
@end
@implementation FFBuilderBackdropView
- (BOOL)isOpaque { return YES; }
- (void)drawRect:(NSRect)dirty {
    (void)dirty;
    NSRect b = self.bounds;
    [[[NSGradient alloc] initWithStartingColor:color(.037,.095,.21)
                                 endingColor:color(.018,.034,.095)] drawInRect:b angle:90];
    glow(NSMakePoint(85,0), 520, color(.06,.30,.56,.58));
    glow(NSMakePoint(NSWidth(b)*.77,-115), 580, color(.20,.20,.51,.42));
    for (int i=0; i<5; ++i) {
        NSBezierPath* trail = [NSBezierPath bezierPath];
        [trail moveToPoint:NSMakePoint(0,86+i*2)];
        [trail curveToPoint:NSMakePoint(NSWidth(b)*.76,-10)
              controlPoint1:NSMakePoint(380,140-i*8) controlPoint2:NSMakePoint(600,-52+i*22)];
        [color(.48,.82,1,.068) setStroke];
        trail.lineWidth = .65;
        [trail stroke];
    }
}
@end

@interface FFBuilderEmblemView : FFBuilderCanvas
@end
@implementation FFBuilderEmblemView
- (void)drawRect:(NSRect)dirty {
    (void)dirty;
    const CGFloat x = NSMidX(self.bounds), y = NSMidY(self.bounds);
    glow({x,y},x,color(.12,.77,1,.65));
    const NSPoint top{x,y-29}, foot{x,y+29}, left{x-15,y-4}, right{x+15,y-4};
    const NSPoint a{x-7,y-7}, b{x+6,y-3}, c{x-1,y+12};
    polygon({top,left,a},color(.57,.94,1));
    polygon({top,a,b},color(.87,1,1));
    polygon({top,b,right},color(.26,.80,1));
    polygon({a,left,c},color(.17,.57,.97));
    polygon({a,c,b},color(.50,.90,1));
    polygon({c,b,right},color(.11,.67,.91));
    polygon({left,c,foot},color(.12,.38,.84));
    polygon({right,c,foot},color(.44,.92,1));
    sparkle(x-11,y-10,7,FFBuilderInk());
    sparkle(x+19,y+8,4,FFBuilderAccent());
    sparkle(x+12,y-19,2.3,FFBuilderInk());
}
@end

@implementation FFBuilderPanel {
    FFBuilderDust* sky_;
}
- (void)setLandscapeHeight:(CGFloat)value {
    _landscapeHeight = value;
    if (!sky_) {
        sky_ = [[FFBuilderDust alloc] initWithFrame:NSZeroRect overLandscape:YES];
        [self addSubview:sky_];
    }
    sky_.frame = NSMakeRect(6,NSHeight(self.bounds)-value,NSWidth(self.bounds)-12,value*.36);
    sky_.hidden = value <= 30;
    self.needsDisplay = YES;
}
- (void)drawRect:(NSRect)dirty {
    (void)dirty;
    NSRect b = NSInsetRect(self.bounds, 1, 1);
    NSBezierPath* edge = [NSBezierPath bezierPathWithRoundedRect:b xRadius:15 yRadius:15];
    [NSGraphicsContext saveGraphicsState];
    [edge addClip];
    [[[NSGradient alloc] initWithStartingColor:color(.080,.161,.335)
                                 endingColor:color(.043,.092,.216)] drawInRect:b angle:90];
    if (self.tint) glow({35,-62},220,[self.tint colorWithAlphaComponent:.15]);
    if (self.landscapeHeight > 30)
        landscape(NSMakeRect(0,NSMaxY(b)-self.landscapeHeight,NSWidth(self.bounds),self.landscapeHeight));
    [NSGraphicsContext restoreGraphicsState];
    [color(.60,.78,1,.39) setStroke];
    edge.lineWidth = 1;
    [edge stroke];
    NSBezierPath* inner = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(b,2,2)
                                                        xRadius:13 yRadius:13];
    [color(.46,.67,.91,.16) setStroke];
    inner.lineWidth = .5;
    [inner stroke];
}
@end

NSView* FFBuilderBackdrop(NSRect frame) {
    NSView* backdrop = [[FFBuilderBackdropView alloc] initWithFrame:frame];
    FFBuilderDust* sky = [[FFBuilderDust alloc]
        initWithFrame:NSMakeRect(0,0,NSWidth(frame),96) overLandscape:NO];
    sky.autoresizingMask = NSViewWidthSizable;
    [backdrop addSubview:sky];
    return backdrop;
}
NSView* FFBuilderEmblem(NSView* parent) {
    auto* emblem = [[FFBuilderEmblemView alloc] initWithFrame:NSZeroRect];
    [parent addSubview:emblem];
    return emblem;
}
NSTextField* FFBuilderLabel(NSView* parent, NSString* text, CGFloat size,
                            NSFontWeight weight, NSColor* ink) {
    NSTextField* field = [NSTextField labelWithString:text];
    field.font = [NSFont systemFontOfSize:size weight:weight];
    field.textColor = ink;
    field.lineBreakMode = NSLineBreakByTruncatingTail;
    [parent addSubview:field];
    return field;
}
NSButton* FFBuilderButton(NSView* parent, NSString* title, NSString* symbol,
                          id target, SEL action, bool primary) {
    NSButton* button = [NSButton buttonWithTitle:title target:target action:action];
    button.bezelStyle = NSBezelStyleRounded;
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000
    if (@available(macOS 26.0, *)) button.bezelStyle = NSBezelStyleGlass;
#endif
    button.font = [NSFont systemFontOfSize:primary ? 15 : 13 weight:NSFontWeightSemibold];
    button.contentTintColor = FFBuilderInk();
    button.bezelColor = primary ? color(.04,.40,.81) : color(.14,.28,.49);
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
NSView* FFBuilderRule(NSView* parent) {
    NSBox* rule = [[NSBox alloc] initWithFrame:NSZeroRect];
    rule.boxType = NSBoxSeparator;
    [parent addSubview:rule];
    return rule;
}
NSImageView* FFBuilderSymbol(NSView* parent, NSString* symbol, NSColor* tint) {
    auto* view = [NSImageView imageViewWithImage:[NSImage imageWithSystemSymbolName:symbol accessibilityDescription:nil]];
    view.symbolConfiguration = [NSImageSymbolConfiguration configurationWithPointSize:18 weight:NSFontWeightMedium];
    view.contentTintColor = tint;
    [parent addSubview:view];
    return view;
}

@implementation FFBuilderGroup {
    NSImageView* icon_;
    NSTextField* heading_;
    NSMutableArray<NSButton*>* checks_;
    NSMutableArray<NSTextField*>* captions_;
    NSMutableArray<NSButton*>* buttons_;
    NSMutableArray<NSTextField*>* fields_;
    NSView* rule_;
    NSTextField* note_;
}
- (instancetype)initWithTitle:(NSString*)title symbol:(NSString*)symbol color:(NSColor*)tint {
    if ((self = [super initWithFrame:NSZeroRect])) {
        self.tint = tint;
        self.accessibilityElement = YES;
        self.accessibilityRole = NSAccessibilityGroupRole;
        self.accessibilityLabel = title;
        icon_ = FFBuilderSymbol(self, symbol, tint);
        heading_ = FFBuilderLabel(self, title, 17, NSFontWeightSemibold, tint);
        rule_ = FFBuilderRule(self);
        checks_ = [NSMutableArray array];
        captions_ = [NSMutableArray array];
        buttons_ = [NSMutableArray array];
        fields_ = [NSMutableArray array];
    }
    return self;
}
- (NSArray<NSButton*>*)features { return checks_; }
- (NSArray<NSButton*>*)fileButtons { return buttons_; }
- (NSArray<NSTextField*>*)fileFields { return fields_; }
- (NSButton*)addFeature:(NSString*)title caption:(NSString*)caption help:(NSString*)help
                 target:(id)target action:(SEL)action {
    NSButton* check = [NSButton checkboxWithTitle:title target:target action:action];
    check.font = [NSFont systemFontOfSize:14 weight:NSFontWeightSemibold];
    if ([title hasSuffix:@" · Preview"]) {
        NSMutableAttributedString* label = [[NSMutableAttributedString alloc] initWithString:title attributes:@{
            NSFontAttributeName: check.font, NSForegroundColorAttributeName: FFBuilderInk()
        }];
        [label addAttributes:@{NSFontAttributeName:[NSFont systemFontOfSize:12 weight:NSFontWeightRegular],
                               NSForegroundColorAttributeName:FFBuilderMuted()}
                       range:[title rangeOfString:@" · Preview" options:NSBackwardsSearch]];
        check.attributedTitle = label;
    }
    check.toolTip = help;
    check.accessibilityHelp = help;
    [self addSubview:check];
    [checks_ addObject:check];
    [captions_ addObject:FFBuilderLabel(self,caption,12.5,NSFontWeightRegular,FFBuilderMuted())];
    return check;
}
- (NSButton*)addFile:(NSString*)name target:(id)target action:(SEL)action {
    NSTextField* field = FFBuilderLabel(self,@"",12.5,NSFontWeightMedium,FFBuilderMuted());
    field.lineBreakMode = NSLineBreakByTruncatingMiddle;
    field.accessibilityLabel = name;
    [fields_ addObject:field];
    NSButton* button = FFBuilderButton(self,@"Choose…",nil,target,action);
    button.toolTip = [@"Choose " stringByAppendingString:name];
    button.accessibilityLabel = button.toolTip;
    [buttons_ addObject:button];
    return button;
}
- (void)addNote:(NSString*)text {
    note_ = FFBuilderLabel(self,text,12,NSFontWeightRegular,FFBuilderMuted());
}
- (CGFloat)minimumHeight {
    // A compact row still fits both lines and the native control height.
    return 37 + 41*static_cast<CGFloat>(checks_.count) + 15 +
        34*static_cast<CGFloat>(fields_.count+(note_ ? 1 : 0));
}
- (CGFloat)preferredHeight {
    return 43 + 44*static_cast<CGFloat>(checks_.count) + 17 +
        36*static_cast<CGFloat>(fields_.count+(note_ ? 1 : 0));
}
- (void)layout {
    [super layout];
    const CGFloat width = NSWidth(self.bounds);
    const bool compact = NSHeight(self.bounds) < self.preferredHeight;
    const CGFloat top = compact ? 37 : 43, row = compact ? 41 : 44, file = compact ? 34 : 36;
    icon_.frame = NSMakeRect(17,top-29,24,23);
    heading_.frame = NSMakeRect(47,top-29,width-66,23);
    const CGFloat extra = std::max<CGFloat>(0, NSHeight(self.bounds) -
                                            (compact ? self.minimumHeight : self.preferredHeight));
    const CGFloat stride = row + std::floor(extra / static_cast<CGFloat>(checks_.count+1));
    CGFloat y = top + std::floor((stride-row)*.5);
    for (NSUInteger i=0; i<checks_.count; ++i) {
        checks_[i].frame = NSMakeRect(16,y,width-32,22);
        captions_[i].frame = NSMakeRect(37,y+21,width-49,19);
        y += stride;
    }
    y = NSHeight(self.bounds) - (compact ? 9 : 11) - file*static_cast<CGFloat>(fields_.count+(note_ ? 1 : 0));
    rule_.frame = NSMakeRect(18,y-5,width-36,1);
    for (NSUInteger i=0; i<fields_.count; ++i) {
        fields_[i].frame = NSMakeRect(17,y+10,width-132,20);
        buttons_[i].frame = NSMakeRect(width-108,y+4,90,30);
        y += file;
    }
    if (note_) note_.frame = NSMakeRect(17,y+10,width-31,19);
}
@end
