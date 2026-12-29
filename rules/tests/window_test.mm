// Oeffnet das echte Fenster auf dem Mac, wartet auf die Verbindung, klickt eine
// Note hinein und speichert ein Bild. Aufruf ueber fenster_test.py.
#import <Cocoa/Cocoa.h>

#include <functional>

#include "check.h"
#include "mini_host.h"

static MiniHost h;
static bool Wait(double seconds, const std::function<bool()>& done) {
  NSDate* end = [NSDate dateWithTimeIntervalSinceNow:seconds];
  for (;;) {
    if (h.callback.exchange(false)) h.plugin->on_main_thread(h.plugin);
    if (done()) return true;
    if ([end timeIntervalSinceNow] <= 0) return false;
    [[NSRunLoop mainRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.01]];
  }
}
static bool Has(const char* text) { return h.Save().find(text) != std::string::npos; }
static void Mouse(NSView* v, NSEventType type, double x, double y, int clicks) {
  const double k = v.bounds.size.width / 680;
  const NSPoint p = [v convertPoint:NSMakePoint(x * k, y * k) toView:nil];
  NSEvent* e = [NSEvent mouseEventWithType:type location:p modifierFlags:0 timestamp:0 windowNumber:v.window.windowNumber context:nil eventNumber:0 clickCount:clicks pressure:1];
  if (type == NSEventTypeLeftMouseDown) [v mouseDown:e];
  if (type == NSEventTypeLeftMouseDragged) [v mouseDragged:e];
  if (type == NSEventTypeLeftMouseUp) [v mouseUp:e];
  if (type == NSEventTypeMouseMoved) [v mouseMoved:e];
}
static NSInteger Colors(NSBitmapImageRep* rep) {
  NSMutableSet* s = [NSMutableSet set];
  for (NSInteger y = 0; y < rep.pixelsHigh; y += 3) for (NSInteger x = 0; x < rep.pixelsWide; x += 3) [s addObject:[[rep colorAtX:x y:y] description]];
  return s.count;
}

int main(int argc, char** argv) {
  @autoreleasepool {
    if (argc < 3) return 2;
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    if (!h.Load(argv[1])) return 1;
    auto* gui = h.Ext<clap_plugin_gui_t>(CLAP_EXT_GUI);
    CHECK(gui && gui->is_api_supported(h.plugin, CLAP_WINDOW_API_COCOA, false), "Fenster wird angeboten");
    CHECK(Wait(10, [] { return Has("clip 0 32") && Has("note 6 31 "); }), "verbunden, Clip gelesen, auch ohne Fenster");
    uint32_t w = 0, hh = 0;
    CHECK(gui->create(h.plugin, CLAP_WINDOW_API_COCOA, false), "Fenster erzeugt");
    gui->get_size(h.plugin, &w, &hh);
    NSWindow* win = [[NSWindow alloc] initWithContentRect:NSMakeRect(50, 50, w, hh) styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
    clap_window_t cw{};
    cw.api = CLAP_WINDOW_API_COCOA;
    cw.cocoa = (__bridge void*)win.contentView;
    CHECK(gui->set_parent(h.plugin, &cw), "in die Flaeche der DAW gesetzt");
    gui->show(h.plugin);
    [win orderFrontRegardless];
    NSView* v = win.contentView.subviews.firstObject;
    CHECK(v && v.isFlipped, "Zeichenflaeche da");

    const double x = 124 + 524.0 / 32 * 3.5, y = 44 + 14 * 17 + 8;
    Mouse(v, NSEventTypeMouseMoved, x, y, 0);
    Mouse(v, NSEventTypeLeftMouseDown, x, y, 1);
    Mouse(v, NSEventTypeLeftMouseUp, x, y, 1);
    CHECK(Has("note 1 3 89 "), "Klick setzt eine Note");
    CHECK(h.dirty, "Aenderung wird dem Projekt gemeldet");
    // eine Regel dazu, am ersten Knopf ziehen und auf ihr stehen bleiben
    auto click = [&](double px, double py) { Mouse(v, NSEventTypeMouseMoved, px, py, 0); Mouse(v, NSEventTypeLeftMouseDown, px, py, 1); Mouse(v, NSEventTypeLeftMouseUp, px, py, 1); };
    click(60, 44 + 9 * 17 + 8);
    click(100, 368);
    Mouse(v, NSEventTypeLeftMouseDown, 177, 368, 1);
    Mouse(v, NSEventTypeLeftMouseDragged, 177, 344, 1);
    Mouse(v, NSEventTypeLeftMouseUp, 177, 344, 1);
    CHECK(Has("rule 6 1 0 5 1 0 0 -1 0 0 0"), "Regel angelegt und am Knopf gedreht");
    Wait(.8, [] { return false; });
    CHECK(v.subviews.count == 2 && !v.subviews[0].hidden, "Positionsbalken laeuft als eigene Flaeche");

    NSBitmapImageRep* rep = [v bitmapImageRepForCachingDisplayInRect:v.bounds];
    [v cacheDisplayInRect:v.bounds toBitmapImageRep:rep];
    [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:[NSString stringWithUTF8String:argv[2]] atomically:YES];
    const NSInteger colors = Colors(rep);
    std::printf("    %ld Farben, %ld x %ld\n", static_cast<long>(colors), static_cast<long>(rep.pixelsWide), static_cast<long>(rep.pixelsHigh));
    CHECK(colors > 100, "gezeichnet");

    uint32_t nw = 1360, nh = 1600;
    gui->adjust_size(h.plugin, &nw, &nh);
    CHECK(nw == 1360 && nh == 1476, "Seitenverhaeltnis bleibt");
    gui->set_size(h.plugin, nw, nh);
    CHECK(v.frame.size.width == 1360, "Fenster vergroessert");
    gui->destroy(h.plugin);
    CHECK(win.contentView.subviews.count == 0, "Fenster aufgeraeumt");
    for (int i = 0; i < 20; ++i) { gui->create(h.plugin, CLAP_WINDOW_API_COCOA, false); gui->set_parent(h.plugin, &cw); gui->show(h.plugin); Wait(.02, [] { return false; }); gui->hide(h.plugin); gui->destroy(h.plugin); }
    CHECK(win.contentView.subviews.count == 0, "zwanzigmal auf und zu");
    h.plugin->destroy(h.plugin);
    return DONE();
  }
}
