// CLapi - Fenster auf dem Mac: eine WKWebView (das eingebaute Safari) in der
// Flaeche, die Bitwig bereitstellt.
#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>

#include <clap/ext/gui.h>

#include "gui/gui.h"

#if !__has_feature(objc_arc)
#error "gui_mac.mm braucht -fobjc-arc"
#endif

// Klassennamen gelten auf dem Mac prozessweit, daher eindeutig mit Version.
@interface CLapiBridge_0_1 : NSObject <WKScriptMessageHandler, WKNavigationDelegate>
@property(nonatomic, assign) clapi::GuiOwner* owner;
@property(nonatomic, assign) BOOL ready;
@property(nonatomic, weak) WKWebView* web;
- (void)tick;
- (void)loadPage;
@end

@interface CLapiWebView_0_1 : WKWebView
@end

@implementation CLapiWebView_0_1
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }   // erster Klick bedient gleich, statt nur das Fenster zu holen
@end

@implementation CLapiBridge_0_1
- (void)userContentController:(WKUserContentController*)controller
      didReceiveScriptMessage:(WKScriptMessage*)message {
  if (!self.owner || ![message.body isKindOfClass:[NSDictionary class]]) return;
  NSDictionary* body = message.body;
  NSString* type = body[@"type"];
  if (![type isKindOfClass:[NSString class]]) return;
  if ([type isEqualToString:@"ready"]) {
    self.ready = YES;
    self.owner->OnGuiReady();
    return;
  }
  if ([type isEqualToString:@"play"]) {
    self.owner->OnGuiPreview([body[@"on"] boolValue]);
    return;
  }
  NSString* text = body[@"text"];
  if (![text isKindOfClass:[NSString class]]) return;
  const char* utf8 = text.UTF8String;
  if (!utf8) return;
  if ([type isEqualToString:@"score"]) self.owner->OnGuiScore(utf8);
  if ([type isEqualToString:@"state"]) self.owner->OnGuiState(utf8);
}

- (void)loadPage {
  self.ready = NO;
  NSString* html = [[NSString alloc] initWithBytes:clapi::kUiHtml
                                            length:clapi::kUiHtmlSize
                                          encoding:NSUTF8StringEncoding];
  [self.web loadHTMLString:html baseURL:nil];
}

- (void)webViewWebContentProcessDidTerminate:(WKWebView*)webView { [self loadPage]; }

- (void)tick {
  if (!self.owner || !self.ready || self.web.window == nil) return;
  const clapi::GuiStatus s = self.owner->Status();
  NSString* js = [NSString stringWithFormat:@"clapi.tick(%.5f,%d,%.4f,%u)", s.position, s.mode, s.tempo, s.notes];
  [self.web evaluateJavaScript:js completionHandler:nil];
}
@end

namespace clapi {
namespace {

class MacGui : public Gui {
 public:
  MacGui(GuiOwner* owner, uint32_t width, uint32_t height) {
    bridge_ = [CLapiBridge_0_1 new];
    bridge_.owner = owner;
    WKWebViewConfiguration* config = [WKWebViewConfiguration new];
    config.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
    [config.userContentController addScriptMessageHandler:bridge_ name:@"clapi"];
    web_ = [[CLapiWebView_0_1 alloc] initWithFrame:NSMakeRect(0, 0, width, height) configuration:config];
    web_.navigationDelegate = bridge_;
    web_.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    bridge_.web = web_;
    [bridge_ loadPage];
    __weak CLapiBridge_0_1* weak = bridge_;
    timer_ = [NSTimer timerWithTimeInterval:1.0 / 30 repeats:YES block:^(NSTimer*) { [weak tick]; }];
    [[NSRunLoop mainRunLoop] addTimer:timer_ forMode:NSRunLoopCommonModes];
  }

  ~MacGui() override {
    [timer_ invalidate];
    bridge_.owner = nullptr;
    web_.navigationDelegate = nil;
    [web_.configuration.userContentController removeScriptMessageHandlerForName:@"clapi"];
    [web_ stopLoading];
    [web_ removeFromSuperview];
  }

  bool SetParent(void* native_view) override {
    NSView* parent = (__bridge NSView*)native_view;
    if (!parent) return false;
    [web_ removeFromSuperview];
    [parent addSubview:web_];
    web_.frame = NSMakeRect(0, 0, web_.frame.size.width, web_.frame.size.height);
    return true;
  }

  void SetSize(uint32_t width, uint32_t height) override { web_.frame = NSMakeRect(0, 0, width, height); }
  void Show(bool visible) override { web_.hidden = !visible; }

  void LoadState(const std::string& state) override {
    NSString* js = @"clapi.load(null)";
    if (!state.empty()) {
      // Als JSON-Liste mit einem Eintrag verpackt ist jeder Text ein gueltiges JavaScript-Literal
      NSString* text = [NSString stringWithUTF8String:state.c_str()];
      NSData* json = text ? [NSJSONSerialization dataWithJSONObject:@[ text ] options:0 error:nil] : nil;
      NSString* literal = json ? [[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding] : nil;
      if (literal) js = [NSString stringWithFormat:@"clapi.load(%@[0])", literal];
    }
    [web_ evaluateJavaScript:js completionHandler:nil];
  }

 private:
  CLapiBridge_0_1* bridge_;
  CLapiWebView_0_1* web_;
  NSTimer* timer_;
};

}  // namespace

std::unique_ptr<Gui> CreateGui(GuiOwner* owner, uint32_t width, uint32_t height) {
  return std::unique_ptr<Gui>(new MacGui(owner, width, height));
}
const char* GuiApi() { return CLAP_WINDOW_API_COCOA; }

}  // namespace clapi
