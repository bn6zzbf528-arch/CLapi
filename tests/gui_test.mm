// CLapi - oeffnet das echte Fenster auf dem Mac, prueft den Weg
// Oberflaeche -> Plugin -> Noten und speichert ein Bild davon.
#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>

#include <cmath>
#include <functional>
#include <memory>

#include "mini_host.h"

static int failures = 0;
#define CHECK(c, what) do { if (!(c)) { ++failures; std::printf("FEHLER Zeile %d: %s\n", __LINE__, what); } else std::printf("ok  %s\n", what); } while (0)

static bool Wait(double seconds, const std::function<bool()>& done) {
  NSDate* end = [NSDate dateWithTimeIntervalSinceNow:seconds];
  while (!done() && [end timeIntervalSinceNow] > 0)
    [[NSRunLoop mainRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:.02]];
  return done();
}
static WKWebView* FindWeb(NSView* v) {
  if ([v isKindOfClass:[WKWebView class]]) return (WKWebView*)v;
  for (NSView* c in v.subviews) if (WKWebView* w = FindWeb(c)) return w;
  return nil;
}
static NSString* Js(WKWebView* web, NSString* code) {
  __block NSString* out = nil;
  auto done = std::make_shared<bool>(false);
  [web evaluateJavaScript:code completionHandler:^(id r, NSError* e) { out = e ? e.description : [NSString stringWithFormat:@"%@", r]; *done = true; }];
  Wait(10, [&] { return *done; });
  return out ?: @"(keine Antwort)";
}
static int Notes(MiniHost& h, double from, double beats) {
  int on = 0;
  for (double b = from; b < from + beats; b += 512 / 48000.0 * 2) {
    h.Process(b, true, 120, 512);
    for (auto& e : h.out) on += reinterpret_cast<const clap_event_header_t*>(e.data())->type == CLAP_EVENT_NOTE_ON;
  }
  return on;
}

int main(int argc, char** argv) {
  @autoreleasepool {
    if (argc < 2) return 2;
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    MiniHost h;
    if (!h.Load(argv[1])) return 1;
    h.plugin->activate(h.plugin, 48000, 32, 4096);
    h.plugin->start_processing(h.plugin);
    auto* gui = h.Ext<clap_plugin_gui_t>(CLAP_EXT_GUI);
    CHECK(gui && gui->is_api_supported(h.plugin, CLAP_WINDOW_API_COCOA, false), "Fenster wird angeboten");
    if (!gui) return 1;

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
    WKWebView* web = FindWeb(win.contentView);
    CHECK(web != nil, "WebView da");

    CHECK(Wait(40, [&] { return h.Save().find("clapi 1") != std::string::npos; }), "Oberflaeche hat ihre Partitur geschickt");
    std::printf("    Safari-Kern: %s\n", Js(web, @"navigator.userAgent").UTF8String);
    CHECK(!h.dirty, "Oeffnen allein gilt nicht als Aenderung");
    CHECK(Notes(h, 0, 15.9) == 13, "Beispielprojekt spielt 13 Noten");

    h.Process(130.5 / 4, true, 120, 512);
    CHECK(Wait(5, [&] { return Js(web, @"[S.view.start,T.mode].join()").UTF8String == std::string("128,1"); }), "Anzeige folgt der Position");
    // Auf dem Runner ist das Fenster verdeckt, dort zeichnet niemand von selbst: drei Bilder von Hand
    Js(web, @"for(let i=0;i<3;i++){dirty=true;frame(performance.now());}'ok'");
    NSString* drawn = Js(web, @"['cvSum','cvAmp'].map(id=>{const c=document.getElementById(id),d=c.getContext('2d').getImageData(0,0,c.width,c.height).data,s=new Set();for(let i=0;i<d.length;i+=4)s.add(d[i]<<16|d[i+1]<<8|d[i+2]);return s.size;}).join()");
    std::printf("    Farben in Result und Volume: %s\n", drawn.UTF8String);
    int c1 = 0, c2 = 0;
    CHECK(std::sscanf(drawn.UTF8String, "%d,%d", &c1, &c2) == 2 && c1 > 50 && c2 > 30, "Kurven sind gezeichnet");
    auto shot = std::make_shared<bool>(false);
    [web takeSnapshotWithConfiguration:nil completionHandler:^(NSImage* img, NSError* e) {
      if (img && argc > 2) {
        NSBitmapImageRep* rep = [NSBitmapImageRep imageRepWithData:img.TIFFRepresentation];
        [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:[NSString stringWithUTF8String:argv[2]] atomically:YES];
      }
      if (e) std::printf("    Bild: %s\n", e.description.UTF8String);
      *shot = img != nil;
    }];
    CHECK(Wait(10, [&] { return *shot; }), "Bild gespeichert");

    Js(web, @"S.layers[0].name='M\u00fcller \"x\"';S.amp.objs.length=1;changed();buildLayers();'ok'");
    CHECK(Wait(5, [&] { return h.dirty; }), "Aenderung wird dem Projekt gemeldet");
    Wait(.3, [] { return false; });
    CHECK(Notes(h, 0, 15.9) == 1, "geaenderte Partitur spielt 1 Note");
    const std::string saved = h.Save();

    gui->destroy(h.plugin);
    CHECK(FindWeb(win.contentView) == nil, "Fenster aufgeraeumt");
    CHECK(Notes(h, 0, 15.9) == 1, "spielt ohne Fenster weiter");
    gui->create(h.plugin, CLAP_WINDOW_API_COCOA, false);
    gui->set_parent(h.plugin, &cw);
    gui->set_size(h.plugin, 900, 700);
    web = FindWeb(win.contentView);
    CHECK(Wait(20, [&] { return Js(web, @"typeof S==='undefined'?'':S.layers[0].name").UTF8String == std::string("M\u00fcller \"x\""); }), "Zustand nach erneutem Oeffnen wieder da");
    Wait(.5, [] { return false; });
    CHECK(h.Save() == saved, "erneutes Oeffnen veraendert nichts");

    h.Process(0, false, 120, 512);
    CHECK(Wait(5, [&] { return Js(web, @"T.mode").UTF8String == std::string("0"); }), "Stopp kommt in der Anzeige an");
    Js(web, @"document.querySelector('#play').click()");
    int on = 0;
    CHECK(Wait(5, [&] { h.Process(0, false, 120, 512); for (auto& e : h.out) on += reinterpret_cast<const clap_event_header_t*>(e.data())->type == CLAP_EVENT_NOTE_ON; return on > 0; }), "Vorhoeren bei stehender DAW");

    gui->destroy(h.plugin);
    h.plugin->stop_processing(h.plugin);
    h.plugin->deactivate(h.plugin);
    h.plugin->destroy(h.plugin);
    std::printf(failures ? "%d Fehler\n" : "Alles in Ordnung\n", failures);
    return failures ? 1 : 0;
  }
}
