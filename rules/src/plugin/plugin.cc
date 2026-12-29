// Rules - die Huelle: ein Noteneffekt, der alle Noten unveraendert durchreicht.
// Seine Arbeit macht er ueber die Extension am Clip.
#include <clap/clap.h>
#include <clap/ext/track-info.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <string>

#include "core/document.h"
#include "link/link.h"
#include "ui/surface.h"
#include "ui/window.h"

namespace rules {
namespace {

constexpr double kStartScale = 1.2, kMinScale = .7, kMaxScale = 4;

}  // namespace

double Now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

namespace {

class Plugin {
 public:
  clap_plugin_t clap{};
  const clap_host_t* host = nullptr;
  Document doc;
  Surface surface{&doc};
  std::unique_ptr<Window> window;
  std::unique_ptr<Link> link;
  uint32_t width = static_cast<uint32_t>(Surface::kWidth * kStartScale), height = static_cast<uint32_t>(Surface::kHeight * kStartScale);

  void Start() {
    ReadTrack();
    const clap_host_t* h = host;
    link.reset(new Link([h] { h->request_callback(h); }));
  }
  void Pump() {                                  // Hauptthread
    if (!link) return;
    bool on = false;
    const auto lines = link->TakeLines(&on);
    if (!on) doc.Connected(false);
    const double now = Now();
    for (auto& l : lines) doc.Receive(l, now);
    doc.Tick(now);
    link->Send(doc.TakeOutgoing());
    if (doc.TakeDirty()) MarkDirty();
  }
  void MarkDirty() {
    auto* st = static_cast<const clap_host_state_t*>(host->get_extension(host, CLAP_EXT_STATE));
    if (st && st->mark_dirty) st->mark_dirty(host);
  }
  void ReadTrack() {
    auto* t = static_cast<const clap_host_track_info_t*>(host->get_extension(host, CLAP_EXT_TRACK_INFO));
    if (!t) t = static_cast<const clap_host_track_info_t*>(host->get_extension(host, CLAP_EXT_TRACK_INFO_COMPAT));
    clap_track_info_t info{};
    if (t && t->get && t->get(host, &info) && (info.flags & CLAP_TRACK_INFO_HAS_TRACK_NAME)) doc.SetOwnTrack(std::string(info.name, strnlen(info.name, sizeof(info.name))));
  }
  void Fit(uint32_t* w, uint32_t* h) const {     // immer im selben Seitenverhaeltnis
    const double k = std::min(kMaxScale, std::max(kMinScale, std::min(*w / Surface::kWidth, *h / Surface::kHeight)));
    *w = static_cast<uint32_t>(std::lround(Surface::kWidth * k));
    *h = static_cast<uint32_t>(std::lround(Surface::kHeight * k));
  }
};

Plugin* Self(const clap_plugin_t* p) { return static_cast<Plugin*>(p->plugin_data); }

bool StateSave(const clap_plugin_t* plugin, const clap_ostream_t* s) {
  Plugin* self = Self(plugin);
  self->doc.Remember("windowWidth", static_cast<int>(self->width));
  const std::string text = self->doc.Save();
  for (size_t at = 0; at < text.size();) {
    const int64_t n = s->write(s, text.data() + at, text.size() - at);
    if (n <= 0) return false;
    at += static_cast<size_t>(n);
  }
  return true;
}
bool StateLoad(const clap_plugin_t* plugin, const clap_istream_t* s) {
  Plugin* self = Self(plugin);
  std::string text;
  char b[4096];
  for (;;) {
    const int64_t n = s->read(s, b, sizeof(b));
    if (n < 0) return false;
    if (n == 0) break;
    text.append(b, static_cast<size_t>(n));
    if (text.size() > (32u << 20)) return false;
  }
  if (!self->doc.Load(text)) return false;
  if (!self->window) {
    self->width = static_cast<uint32_t>(std::max(1, self->doc.Look("windowWidth", static_cast<int>(self->width))));
    self->height = 100000;
    self->Fit(&self->width, &self->height);
  }
  return true;
}
const clap_plugin_state_t kState = {StateSave, StateLoad};

uint32_t NotePortsCount(const clap_plugin_t*, bool) { return 1; }
bool NotePortsGet(const clap_plugin_t*, uint32_t index, bool is_input, clap_note_port_info_t* info) {
  if (index != 0) return false;
  std::memset(info, 0, sizeof(*info));
  info->id = is_input ? 0 : 1;
  info->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI | CLAP_NOTE_DIALECT_MIDI_MPE;
  info->preferred_dialect = CLAP_NOTE_DIALECT_CLAP;
  std::snprintf(info->name, sizeof(info->name), "%s", is_input ? "Notes In" : "Notes Out");
  return true;
}
const clap_plugin_note_ports_t kNotePorts = {NotePortsCount, NotePortsGet};

const clap_plugin_track_info_t kTrackInfo = {[](const clap_plugin_t* p) { Self(p)->ReadTrack(); }};

bool GuiSupported(const clap_plugin_t*, const char* api, bool floating) { return WindowApi() && !floating && !std::strcmp(api, WindowApi()); }
bool GuiPreferred(const clap_plugin_t*, const char** api, bool* floating) { *api = WindowApi(); *floating = false; return WindowApi() != nullptr; }
bool GuiCreate(const clap_plugin_t* p, const char* api, bool floating) {
  if (!GuiSupported(p, api, floating)) return false;
  Plugin* self = Self(p);
  if (const double room = WindowRoom()) {        // nie groesser als der Bildschirm
    uint32_t w = self->width, h = std::min(self->height, static_cast<uint32_t>(std::max(300.0, room)));
    self->Fit(&w, &h);
    self->width = w;
    self->height = h;
  }
  self->window = CreateRulesWindow(&self->surface, {[](void* x) { static_cast<Plugin*>(x)->Pump(); }, self}, self->width, self->height);
  return self->window != nullptr;
}
void GuiDestroy(const clap_plugin_t* p) { Self(p)->window.reset(); }
bool GuiScale(const clap_plugin_t*, double) { return false; }
bool GuiGetSize(const clap_plugin_t* p, uint32_t* w, uint32_t* h) { *w = Self(p)->width; *h = Self(p)->height; return true; }
bool GuiCanResize(const clap_plugin_t*) { return true; }
bool GuiHints(const clap_plugin_t*, clap_gui_resize_hints_t* h) {
  *h = {true, true, true, static_cast<uint32_t>(Surface::kWidth), static_cast<uint32_t>(Surface::kHeight)};
  return true;
}
bool GuiAdjust(const clap_plugin_t* p, uint32_t* w, uint32_t* h) { Self(p)->Fit(w, h); return true; }
bool GuiSetSize(const clap_plugin_t* p, uint32_t w, uint32_t h) {
  Plugin* self = Self(p);
  self->Fit(&w, &h);
  self->width = w;
  self->height = h;
  if (self->window) self->window->SetSize(w, h);
  return true;
}
bool GuiSetParent(const clap_plugin_t* p, const clap_window_t* w) { return Self(p)->window && Self(p)->window->SetParent(w->ptr); }
bool GuiTransient(const clap_plugin_t*, const clap_window_t*) { return false; }
void GuiTitle(const clap_plugin_t*, const char*) {}
bool GuiShow(const clap_plugin_t* p) { if (!Self(p)->window) return false; Self(p)->window->Show(true); return true; }
bool GuiHide(const clap_plugin_t* p) { if (!Self(p)->window) return false; Self(p)->window->Show(false); return true; }
const clap_plugin_gui_t kGui = {GuiSupported, GuiPreferred, GuiCreate, GuiDestroy, GuiScale, GuiGetSize, GuiCanResize, GuiHints,
                                GuiAdjust, GuiSetSize, GuiSetParent, GuiTransient, GuiTitle, GuiShow, GuiHide};

bool Init(const clap_plugin_t* p) { Self(p)->Start(); return true; }
void Destroy(const clap_plugin_t* p) { Plugin* s = Self(p); s->window.reset(); s->link.reset(); delete s; }
bool Activate(const clap_plugin_t*, double, uint32_t, uint32_t) { return true; }
void Deactivate(const clap_plugin_t*) {}
bool StartProcessing(const clap_plugin_t*) { return true; }
void StopProcessing(const clap_plugin_t*) {}
void Reset(const clap_plugin_t*) {}
clap_process_status Process(const clap_plugin_t*, const clap_process_t* p) {
  const uint32_t n = p->in_events->size(p->in_events);
  for (uint32_t i = 0; i < n; ++i) p->out_events->try_push(p->out_events, p->in_events->get(p->in_events, i));
  return CLAP_PROCESS_CONTINUE;
}
const void* GetExtension(const clap_plugin_t*, const char* id) {
  if (!std::strcmp(id, CLAP_EXT_STATE)) return &kState;
  if (!std::strcmp(id, CLAP_EXT_NOTE_PORTS)) return &kNotePorts;
  if (!std::strcmp(id, CLAP_EXT_TRACK_INFO) || !std::strcmp(id, CLAP_EXT_TRACK_INFO_COMPAT)) return &kTrackInfo;
  if (!std::strcmp(id, CLAP_EXT_GUI) && WindowApi()) return &kGui;
  return nullptr;
}
void OnMainThread(const clap_plugin_t* p) { Self(p)->Pump(); }

const char* kFeatures[] = {CLAP_PLUGIN_FEATURE_NOTE_EFFECT, CLAP_PLUGIN_FEATURE_UTILITY, nullptr};
const clap_plugin_descriptor_t kDescriptor = {CLAP_VERSION_INIT, "io.github.bn6zzbf528-arch.rules", "Rules", "Rules", "", "", "", RULES_VERSION,
                                              "Playful rules for the notes of a drum clip", kFeatures};

const clap_plugin_t* Create(const clap_plugin_factory_t*, const clap_host_t* host, const char* id) {
  if (!clap_version_is_compatible(host->clap_version) || std::strcmp(id, kDescriptor.id) != 0) return nullptr;
  Plugin* self = new (std::nothrow) Plugin();
  if (!self) return nullptr;
  self->host = host;
  self->clap = {&kDescriptor, self, Init, Destroy, Activate, Deactivate, StartProcessing, StopProcessing, Reset, Process, GetExtension, OnMainThread};
  return &self->clap;
}
uint32_t FactoryCount(const clap_plugin_factory_t*) { return 1; }
const clap_plugin_descriptor_t* FactoryGet(const clap_plugin_factory_t*, uint32_t i) { return i == 0 ? &kDescriptor : nullptr; }
const clap_plugin_factory_t kFactory = {FactoryCount, FactoryGet, Create};
bool EntryInit(const char*) { return true; }
void EntryDeinit() {}
const void* EntryFactory(const char* id) { return std::strcmp(id, CLAP_PLUGIN_FACTORY_ID) ? nullptr : &kFactory; }

}  // namespace
}  // namespace rules

extern "C" {
const clap_plugin_entry_t clap_entry = {CLAP_VERSION_INIT, rules::EntryInit, rules::EntryDeinit, rules::EntryFactory};
}
