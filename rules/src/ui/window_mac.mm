// Rules - das Fenster auf dem Mac: eine einzige selbst gezeichnete Flaeche
// (Core Graphics), keine Web-Technik.
#import <Cocoa/Cocoa.h>
#import <CoreText/CoreText.h>
#import <QuartzCore/QuartzCore.h>

#include <clap/ext/gui.h>

#include <algorithm>
#include <cmath>

#include "ui/window.h"

#if !__has_feature(objc_arc)
#error "window_mac.mm braucht -fobjc-arc"
#endif

namespace {

class MacCanvas : public rules::Canvas {
 public:
  explicit MacCanvas(CGContextRef c) : c_(c), space_(CGColorSpaceCreateWithName(kCGColorSpaceSRGB)) {}
  ~MacCanvas() override { CGColorSpaceRelease(space_); }

  void Fill(const rules::Rect& r, double radius, const rules::Color& c) override {
    SetFill(c);
    Path(r, radius);
    CGContextFillPath(c_);
  }
  void Gradient(const rules::Rect& r, double radius, const rules::Color& a, const rules::Color& b, double angle) override {
    const CGFloat parts[8] = {a.r, a.g, a.b, a.a, b.r, b.g, b.b, b.a};
    CGGradientRef g = CGGradientCreateWithColorComponents(space_, parts, nullptr, 2);
    const double t = angle * M_PI / 180, dx = std::sin(t), dy = -std::cos(t);
    const double half = (std::fabs(r.w * dx) + std::fabs(r.h * dy)) / 2, mx = r.x + r.w / 2, my = r.y + r.h / 2;
    CGContextSaveGState(c_);
    Path(r, radius);
    CGContextClip(c_);
    CGContextDrawLinearGradient(c_, g, CGPointMake(mx - dx * half, my - dy * half), CGPointMake(mx + dx * half, my + dy * half),
                                kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
    CGContextRestoreGState(c_);
    CGGradientRelease(g);
  }
  void FadeBand(const rules::Rect& r, double fade, const rules::Color& c) override {
    const double f = r.h > 0 ? std::min(.5, fade / r.h) : 0;
    const CGFloat parts[16] = {c.r, c.g, c.b, 0, c.r, c.g, c.b, c.a, c.r, c.g, c.b, c.a, c.r, c.g, c.b, 0};
    const CGFloat at[4] = {0, f, 1 - f, 1};
    CGGradientRef g = CGGradientCreateWithColorComponents(space_, parts, at, 4);
    CGContextSaveGState(c_);
    CGContextClipToRect(c_, CGRectMake(r.x, r.y, r.w, r.h));
    CGContextDrawLinearGradient(c_, g, CGPointMake(0, r.y), CGPointMake(0, r.y + r.h), 0);
    CGContextRestoreGState(c_);
    CGGradientRelease(g);
  }
  void Stroke(const rules::Rect& r, double radius, double width, const rules::Color& c) override {
    SetStroke(c);
    CGContextSetLineWidth(c_, width);
    Path(r, radius);
    CGContextStrokePath(c_);
  }
  void Line(double x1, double y1, double x2, double y2, double width, const rules::Color& c) override {
    SetStroke(c);
    CGContextSetLineWidth(c_, width);
    CGContextMoveToPoint(c_, x1, y1);
    CGContextAddLineToPoint(c_, x2, y2);
    CGContextStrokePath(c_);
  }
  void Circle(double x, double y, double radius, const rules::Color& c) override {
    SetFill(c);
    CGContextFillEllipseInRect(c_, CGRectMake(x - radius, y - radius, 2 * radius, 2 * radius));
  }
  void Arc(double x, double y, double radius, double from, double to, double width, const rules::Color& c) override {
    SetStroke(c);
    CGContextSetLineWidth(c_, width);
    CGContextSetLineCap(c_, kCGLineCapButt);
    CGContextBeginPath(c_);
    // Winkel als kurze Sehnen: so ist die Drehrichtung in der gespiegelten Ansicht eindeutig.
    const int n = std::max(2, static_cast<int>(std::fabs(to - from) / 4));
    for (int i = 0; i <= n; ++i) {
      const double a = (from + (to - from) * i / n) * M_PI / 180, px = x + radius * std::cos(a), py = y + radius * std::sin(a);
      if (i) CGContextAddLineToPoint(c_, px, py); else CGContextMoveToPoint(c_, px, py);
    }
    CGContextStrokePath(c_);
  }
  void Text(double x, double baseline, const std::string& utf8, double size, double spacing, const rules::Color& c, Align a) override {
    NSString* s = [NSString stringWithUTF8String:utf8.c_str()];
    if (!s.length) return;
    const CGFloat parts[4] = {c.r, c.g, c.b, c.a};
    CGColorRef color = CGColorCreate(space_, parts);
    CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica"), size, nullptr);
    NSDictionary* look = @{(id)kCTFontAttributeName : (__bridge id)font, (id)kCTForegroundColorAttributeName : (__bridge id)color, (id)kCTKernAttributeName : @(spacing)};
    NSAttributedString* text = [[NSAttributedString alloc] initWithString:s.localizedUppercaseString attributes:look];
    CTLineRef line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)text);
    const double w = CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr) - spacing;
    CGContextSaveGState(c_);
    CGContextTranslateCTM(c_, a == kCenter ? x - w / 2 : a == kRight ? x - w : x, baseline);
    CGContextScaleCTM(c_, 1, -1);                      // die Ansicht zaehlt von oben, Schrift von unten
    CGContextSetTextMatrix(c_, CGAffineTransformIdentity);
    CGContextSetTextPosition(c_, 0, 0);
    CTLineDraw(line, c_);
    CGContextRestoreGState(c_);
    CFRelease(line);
    CFRelease(font);
    CGColorRelease(color);
  }

 private:
  void SetFill(const rules::Color& c) { const CGFloat p[4] = {c.r, c.g, c.b, c.a}; CGContextSetFillColorSpace(c_, space_); CGContextSetFillColor(c_, p); }
  void SetStroke(const rules::Color& c) { const CGFloat p[4] = {c.r, c.g, c.b, c.a}; CGContextSetStrokeColorSpace(c_, space_); CGContextSetStrokeColor(c_, p); }
  void Path(const rules::Rect& r, double radius) {
    const CGRect q = CGRectMake(r.x, r.y, std::max(0.0, r.w), std::max(0.0, r.h));
    const CGFloat k = std::min({radius, q.size.width / 2, q.size.height / 2});
    CGContextBeginPath(c_);
    if (k <= 0) { CGContextAddRect(c_, q); return; }
    CGPathRef p = CGPathCreateWithRoundedRect(q, k, k, nullptr);
    CGContextAddPath(c_, p);
    CGPathRelease(p);
  }
  CGContextRef c_;
  CGColorSpaceRef space_;
};

}  // namespace

static double NowMs() { return NSProcessInfo.processInfo.systemUptime * 1000; }

// Der Positionsbalken liegt als eigene kleine Flaeche darueber. So kann er
// fliessend laufen, ohne dass jedes Mal das ganze Fenster neu gezeichnet wird.
@interface RulesPlayhead_0_2 : NSView
@end
@implementation RulesPlayhead_0_2
- (NSView*)hitTest:(NSPoint)p { return nil; }
@end

// Klassennamen gelten auf dem Mac prozessweit, daher eindeutig mit Version.
@interface RulesView_0_2 : NSView
@property(nonatomic, assign) rules::Surface* surface;
@property(nonatomic, assign) rules::Done done;
@property(nonatomic, assign) unsigned shown;
@property(nonatomic, strong) NSArray<NSView*>* bars;
@end

@implementation RulesView_0_2
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }
- (double)scale { return self.bounds.size.width / rules::Surface::kWidth; }
- (NSPoint)spot:(NSEvent*)e {
  const NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
  const double k = MAX(.01, self.scale);
  return NSMakePoint(p.x / k, p.y / k);
}
- (void)drawRect:(NSRect)dirty {
  if (!self.surface) return;
  CGContextRef c = NSGraphicsContext.currentContext.CGContext;
  CGContextSaveGState(c);
  CGContextScaleCTM(c, self.scale, self.scale);
  MacCanvas canvas(c);
  self.surface->Paint(canvas);
  CGContextRestoreGState(c);
}
- (void)refresh {
  if (!self.surface || self.hiddenOrHasHiddenAncestor) return;
  self.surface->Animate(NowMs());
  rules::Rect at[2];
  double opacity = 0;
  const int n = self.surface->Playhead(rules::Now(), at, &opacity);
  if (!self.bars) {
    self.bars = @[[RulesPlayhead_0_2 new], [RulesPlayhead_0_2 new]];
    for (NSView* b in self.bars) { b.wantsLayer = YES; b.layer.backgroundColor = NSColor.whiteColor.CGColor; b.hidden = YES; [self addSubview:b]; }
  }
  const double k = self.scale;
  [CATransaction begin];
  [CATransaction setDisableActions:YES];
  for (int i = 0; i < 2; ++i) {
    NSView* b = self.bars[i];
    b.hidden = i >= n;
    if (i >= n) continue;
    b.alphaValue = opacity;
    b.frame = NSMakeRect(at[i].x * k, at[i].y * k, at[i].w * k, at[i].h * k);
  }
  [CATransaction commit];
  if (self.surface->revision() == self.shown) return;
  self.shown = self.surface->revision();
  [self setNeedsDisplay:YES];
}
- (void)after {
  if (!self.surface) return;
  if (self.done.call) self.done.call(self.done.self);
  switch (self.surface->cursor()) {
    case rules::Surface::Cursor::kUpDown: [NSCursor.resizeUpDownCursor set]; break;
    case rules::Surface::Cursor::kGrab: [(NSEvent.pressedMouseButtons ? NSCursor.closedHandCursor : NSCursor.openHandCursor) set]; break;
    case rules::Surface::Cursor::kHand: [NSCursor.pointingHandCursor set]; break;
    default: [NSCursor.arrowCursor set];
  }
  [self refresh];
}
- (void)mouseDown:(NSEvent*)e { if (!self.surface) return; const NSPoint p = [self spot:e]; self.surface->Down(p.x, p.y, static_cast<int>(e.clickCount)); [self after]; }
- (void)mouseDragged:(NSEvent*)e { if (!self.surface) return; const NSPoint p = [self spot:e]; self.surface->Drag(p.x, p.y); [self after]; }
- (void)mouseUp:(NSEvent*)e { if (!self.surface) return; self.surface->Up(); const NSPoint p = [self spot:e]; self.surface->Move(p.x, p.y); [self after]; }
- (void)mouseMoved:(NSEvent*)e { if (!self.surface) return; const NSPoint p = [self spot:e]; self.surface->Move(p.x, p.y); [self after]; }
- (void)mouseExited:(NSEvent*)e { if (!self.surface) return; self.surface->Leave(); [NSCursor.arrowCursor set]; [self refresh]; }
- (void)updateTrackingAreas {
  for (NSTrackingArea* t in self.trackingAreas) [self removeTrackingArea:t];
  [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:self.bounds
                                                     options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited | NSTrackingActiveAlways | NSTrackingInVisibleRect
                                                       owner:self userInfo:nil]];
  [super updateTrackingAreas];
}
@end

namespace rules {
namespace {

class MacWindow : public Window {
 public:
  MacWindow(Surface* surface, Done done, uint32_t width, uint32_t height) {
    view_ = [[RulesView_0_2 alloc] initWithFrame:NSMakeRect(0, 0, width, height)];
    view_.wantsLayer = YES;
    view_.surface = surface;
    view_.done = done;
    view_.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    __weak RulesView_0_2* weak = view_;
    timer_ = [NSTimer timerWithTimeInterval:1.0 / 120 repeats:YES block:^(NSTimer*) { [weak refresh]; }];
    [[NSRunLoop mainRunLoop] addTimer:timer_ forMode:NSRunLoopCommonModes];
  }
  ~MacWindow() override {
    [timer_ invalidate];
    view_.surface = nullptr;
    [view_ removeFromSuperview];
  }
  bool SetParent(void* native_view) override {
    NSView* parent = (__bridge NSView*)native_view;
    if (!parent) return false;
    [view_ removeFromSuperview];
    [parent addSubview:view_];
    [view_ setFrameOrigin:NSMakePoint(0, 0)];
    return true;
  }
  void SetSize(uint32_t width, uint32_t height) override { view_.frame = NSMakeRect(0, 0, width, height); [view_ setNeedsDisplay:YES]; }
  void Show(bool visible) override { view_.hidden = !visible; }

 private:
  RulesView_0_2* view_;
  NSTimer* timer_;
};

}  // namespace

std::unique_ptr<Window> CreateRulesWindow(Surface* surface, Done done, uint32_t width, uint32_t height) {
  return std::unique_ptr<Window>(new MacWindow(surface, done, width, height));
}
const char* WindowApi() { return CLAP_WINDOW_API_COCOA; }
double WindowRoom() {
  NSScreen* s = NSScreen.mainScreen;
  return s ? s.visibleFrame.size.height - 60 : 0;            // Platz fuer die Titelleiste
}

}  // namespace rules
