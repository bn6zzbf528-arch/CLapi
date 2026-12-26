// CLapi - die Huelle: verbindet Partitur, Spieler und Fenster mit der DAW.
#include <clap/clap.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include "core/player.h"
#include "core/score.h"
#include "gui/gui.h"

namespace clapi {
namespace {

constexpr uint32_t kDefaultWidth = 1180, kDefaultHeight = 900, kMinWidth = 700, kMinHeight = 420;
constexpr double kBendRange = 48;   // MPE-Standard, in Halbtoenen

union AnyEvent {
  clap_event_header_t header;
  clap_event_note_t note;
  clap_event_note_expression_t expression;
  clap_event_midi_t midi;
};

class Plugin final : public GuiOwner, private Sink {
 public:
  clap_plugin_t clap{};
  const clap_host_t* host = nullptr;

  ~Plugin() override {
    gui.reset();
    delete pending_.exchange(nullptr);
    DrainTrash();
    delete current_;
  }

  // --- Hauptthread ----------------------------------------------------------
  std::unique_ptr<Gui> gui;
  uint32_t width = kDefaultWidth, height = kDefaultHeight;
  std::string score_text, ui_state;

  bool SetScoreText(const std::string& text) {
    std::unique_ptr<Score> s = Score::Parse(text);
    if (!s) return false;
    score_text = text;
    delete pending_.exchange(s.release());   // eine noch nicht abgeholte ist damit ueberholt
    DrainTrash();
    return true;
  }

  void OnGuiReady() override { gui_ready_ = true; if (gui) gui->LoadState(ui_state); }
  void OnGuiScore(const std::string& text) override { SetScoreText(text); }
  void OnGuiState(const std::string& text) override {
    if (text == ui_state) return;
    const bool first = ui_state.empty();
    ui_state = text;
    if (first) return;                       // nur das Beispielprojekt, keine Aenderung des Nutzers
    auto* st = static_cast<const clap_host_state_t*>(host->get_extension(host, CLAP_EXT_STATE));
    if (st && st->mark_dirty) st->mark_dirty(host);
  }
  void OnGuiPreview(bool on) override {
    preview_.store(on);
    if (on && host->request_process) host->request_process(host);
  }
  GuiStatus Status() override {
    GuiStatus s;
    s.position = show_position_.load();
    s.mode = show_mode_.load();
    s.tempo = show_tempo_.load();
    s.notes = show_notes_.load();
    return s;
  }
  void StateLoaded() { if (gui && gui_ready_) gui->LoadState(ui_state); }
  void CloseGui() { gui.reset(); gui_ready_ = false; }

  void Activate(double rate) {
    rate_ = rate;
    player_.SetSampleRate(rate);
    out_.reserve(8192);
  }

  // --- Audiothread ------------------------------------------------------------
  void Reset() { player_ = Player(); player_.SetSampleRate(rate_); player_.SetScore(current_); }

  clap_process_status Process(const clap_process_t* p) {
    out_.clear();
    if (Score* s = pending_.exchange(nullptr)) {
      Score* old = current_;
      current_ = s;
      player_.SetScore(current_);
      if (old) Trash(old);
    }
    if (p->transport) ReadTransport(*p->transport);

    uint32_t done = 0;
    const uint32_t count = p->in_events->size(p->in_events);
    for (uint32_t i = 0; i < count; ++i) {
      const clap_event_header_t* e = p->in_events->get(p->in_events, i);
      if (e->space_id != CLAP_CORE_EVENT_SPACE_ID) continue;
      if (e->type == CLAP_EVENT_TRANSPORT) {
        const uint32_t t = std::min(e->time, p->frames_count);
        if (t > done) { Render(done, t - done); done = t; }
        ReadTransport(*reinterpret_cast<const clap_event_transport_t*>(e));
      } else {
        PassThrough(e);
      }
    }
    if (p->frames_count > done) Render(done, p->frames_count - done);

    std::stable_sort(out_.begin(), out_.end(), [](const AnyEvent& a, const AnyEvent& b) { return a.header.time < b.header.time; });
    for (const AnyEvent& e : out_) p->out_events->try_push(p->out_events, &e.header);
    return CLAP_PROCESS_CONTINUE;
  }

 private:
  void ReadTransport(const clap_event_transport_t& t) {
    if ((t.flags & CLAP_TRANSPORT_HAS_TEMPO) && t.tempo > 0) tempo_ = t.tempo;
    const bool playing = (t.flags & CLAP_TRANSPORT_IS_PLAYING) && (t.flags & CLAP_TRANSPORT_HAS_BEATS_TIMELINE);
    if (playing) {
      position_ = static_cast<double>(t.song_pos_beats) / CLAP_BEATTIME_FACTOR * 4;
      preview_.store(false);
    }
    host_playing_ = playing;
  }

  void Render(uint32_t first, uint32_t frames) {
    const double inc = tempo_ / 15 / rate_;
    const bool preview = !host_playing_ && preview_.load();
    if (preview && mode_ != 2) position_ = 0;         // Vorhoeren beginnt immer vorn
    mode_ = host_playing_ ? 1 : preview ? 2 : 0;
    if (mode_ && current_) { player_.Play(position_, inc, first, frames, *this); position_ += frames * inc; }
    else player_.Stop(first, *this);
    show_position_.store(position_);
    show_mode_.store(mode_);
    show_tempo_.store(tempo_);
    show_notes_.store(notes_);
  }

  void PassThrough(const clap_event_header_t* e) {
    AnyEvent a{};
    switch (e->type) {
      case CLAP_EVENT_NOTE_ON: case CLAP_EVENT_NOTE_OFF: case CLAP_EVENT_NOTE_CHOKE: case CLAP_EVENT_NOTE_EXPRESSION: case CLAP_EVENT_MIDI:
        if (e->size > sizeof(a)) return;
        std::memcpy(&a, e, e->size);
        a.header.size = e->size;
        out_.push_back(a);
        break;
      default: break;
    }
  }

  // Sink: Noten des Spielers in CLAP-Ereignisse uebersetzen
  bool Mpe() const { return current_ && current_->mpe; }
  static clap_event_header_t Header(uint32_t size, uint32_t time, uint16_t type) {
    return clap_event_header_t{size, time, CLAP_CORE_EVENT_SPACE_ID, type, 0};
  }
  void PushNote(uint32_t frame, uint16_t type, int32_t id, int key, double velocity) {
    AnyEvent a{};
    a.note.header = Header(sizeof(a.note), frame, type);
    a.note.note_id = id;
    a.note.key = static_cast<int16_t>(key);
    a.note.velocity = velocity;
    out_.push_back(a);
  }
  void PushExpression(uint32_t frame, int32_t id, int key, clap_note_expression what, double value) {
    AnyEvent a{};
    a.expression.header = Header(sizeof(a.expression), frame, CLAP_EVENT_NOTE_EXPRESSION);
    a.expression.expression_id = what;
    a.expression.note_id = id;
    a.expression.key = static_cast<int16_t>(key);
    a.expression.value = value;
    out_.push_back(a);
  }
  void PushMidi(uint32_t frame, int status, int32_t id, int d1, int d2) {
    AnyEvent a{};
    a.midi.header = Header(sizeof(a.midi), frame, CLAP_EVENT_MIDI);
    a.midi.data[0] = static_cast<uint8_t>(status | (1 + id % 15));   // Kanal 1 bleibt frei (MPE-Hauptkanal)
    a.midi.data[1] = static_cast<uint8_t>(std::min(127, std::max(0, d1)));
    a.midi.data[2] = static_cast<uint8_t>(std::min(127, std::max(0, d2)));
    out_.push_back(a);
  }

  // Eine Note endet so, wie sie begonnen hat, auch wenn das Format zwischendurch gewechselt wird.
  bool StartedAsMpe(int32_t id) const { return mpe_ids_[id & 63] == id; }

  void NoteOn(uint32_t frame, int32_t id, int key, double velocity, double tuning, double volume) override {
    ++notes_;
    const bool curves = current_ && current_->output == Score::Output::kCurves;
    if (Mpe()) {
      mpe_ids_[id & 63] = id;
      if (curves) { Tuning(frame, id, key, tuning); if (current_->volume_curve) Volume(frame, id, key, volume); }
      else Tuning(frame, id, key, 0);
      PushMidi(frame, 0x90, id, key, std::max(1, static_cast<int>(std::lround(velocity * 127))));
      return;
    }
    mpe_ids_[id & 63] = 0;
    PushNote(frame, CLAP_EVENT_NOTE_ON, id, key, velocity);
    if (curves) { Tuning(frame, id, key, tuning); if (current_->volume_curve) Volume(frame, id, key, volume); }
  }
  void NoteOff(uint32_t frame, int32_t id, int key) override {
    if (StartedAsMpe(id)) PushMidi(frame, 0x80, id, key, 0);
    else PushNote(frame, CLAP_EVENT_NOTE_OFF, id, key, 0);
  }
  void Tuning(uint32_t frame, int32_t id, int key, double semitones) override {
    if (StartedAsMpe(id)) {
      const int v = std::min(16383, std::max(0, static_cast<int>(std::lround(8192 + semitones / kBendRange * 8192))));
      PushMidi(frame, 0xE0, id, v & 127, v >> 7);
    } else {
      PushExpression(frame, id, key, CLAP_NOTE_EXPRESSION_TUNING, std::min(120.0, std::max(-120.0, semitones)));
    }
  }
  void Volume(uint32_t frame, int32_t id, int key, double volume) override {
    if (StartedAsMpe(id)) PushMidi(frame, 0xD0, id, static_cast<int>(std::lround(std::min(1.0, volume) * 127)), 0);
    else PushExpression(frame, id, key, CLAP_NOTE_EXPRESSION_VOLUME, std::max(1e-4, volume));
  }

  // Der Audiothread darf keinen Speicher freigeben: ausgediente Partituren
  // kommen in einen kleinen Ring und werden im Hauptthread geloescht.
  void Trash(Score* s) {
    const uint32_t w = trash_write_.load(std::memory_order_relaxed);
    trash_[w % kTrash].store(s, std::memory_order_release);
    trash_write_.store(w + 1, std::memory_order_release);
  }
  void DrainTrash() { for (auto& t : trash_) delete t.exchange(nullptr, std::memory_order_acquire); }

  static constexpr uint32_t kTrash = 16;       // pro neuer Partitur faellt hoechstens eine alte an
  std::atomic<Score*> pending_{nullptr};
  std::atomic<Score*> trash_[kTrash] = {};
  std::atomic<uint32_t> trash_write_{0};
  Score* current_ = nullptr;
  Player player_;
  std::vector<AnyEvent> out_;
  double rate_ = 48000, tempo_ = 120, position_ = 0;
  bool host_playing_ = false, gui_ready_ = false;
  int mode_ = 0;
  uint32_t notes_ = 0;
  int32_t mpe_ids_[64] = {};
  std::atomic<bool> preview_{false};
  std::atomic<double> show_position_{0}, show_tempo_{120};
  std::atomic<int> show_mode_{0};
  std::atomic<uint32_t> show_notes_{0};
};

Plugin* Self(const clap_plugin_t* p) { return static_cast<Plugin*>(p->plugin_data); }

// --- Speichern im Bitwig-Projekt: "CLPI", Version, dann zwei Texte --------------

bool WriteAll(const clap_ostream_t* s, const void* data, uint64_t size) {
  const char* p = static_cast<const char*>(data);
  while (size > 0) {
    const int64_t n = s->write(s, p, size);
    if (n <= 0) return false;
    p += n;
    size -= static_cast<uint64_t>(n);
  }
  return true;
}
bool ReadAll(const clap_istream_t* s, void* data, uint64_t size) {
  char* p = static_cast<char*>(data);
  while (size > 0) {
    const int64_t n = s->read(s, p, size);
    if (n <= 0) return false;
    p += n;
    size -= static_cast<uint64_t>(n);
  }
  return true;
}
bool WriteText(const clap_ostream_t* s, const std::string& t) {
  const uint32_t n = static_cast<uint32_t>(t.size());
  return WriteAll(s, &n, 4) && WriteAll(s, t.data(), n);
}
bool ReadText(const clap_istream_t* s, std::string* t) {
  uint32_t n = 0;
  if (!ReadAll(s, &n, 4) || n > (64u << 20)) return false;
  t->resize(n);
  return n == 0 || ReadAll(s, &(*t)[0], n);
}

bool StateSave(const clap_plugin_t* plugin, const clap_ostream_t* s) {
  Plugin* self = Self(plugin);
  const uint32_t version = 1;
  return WriteAll(s, "CLPI", 4) && WriteAll(s, &version, 4) && WriteText(s, self->score_text) && WriteText(s, self->ui_state);
}
bool StateLoad(const clap_plugin_t* plugin, const clap_istream_t* s) {
  Plugin* self = Self(plugin);
  char magic[4];
  uint32_t version = 0;
  std::string score, state;
  if (!ReadAll(s, magic, 4) || std::memcmp(magic, "CLPI", 4) != 0 || !ReadAll(s, &version, 4) || version != 1) return false;
  if (!ReadText(s, &score) || !ReadText(s, &state)) return false;
  if (!score.empty() && !self->SetScoreText(score)) return false;
  self->ui_state = state;
  self->StateLoaded();
  return true;
}
const clap_plugin_state_t kState = {StateSave, StateLoad};

// --- Notenanschluesse -------------------------------------------------------------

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

// --- Fenster ------------------------------------------------------------------------

bool GuiSupported(const clap_plugin_t*, const char* api, bool floating) { return GuiApi() && !floating && !std::strcmp(api, GuiApi()); }
bool GuiPreferred(const clap_plugin_t*, const char** api, bool* floating) { *api = GuiApi(); *floating = false; return GuiApi() != nullptr; }
bool GuiCreate(const clap_plugin_t* p, const char* api, bool floating) {
  if (!GuiSupported(p, api, floating)) return false;
  Plugin* self = Self(p);
  self->CloseGui();
  self->gui = CreateGui(self, self->width, self->height);
  return self->gui != nullptr;
}
void GuiDestroy(const clap_plugin_t* p) { Self(p)->CloseGui(); }
bool GuiScale(const clap_plugin_t*, double) { return false; }   // der Mac rechnet in logischen Punkten
bool GuiGetSize(const clap_plugin_t* p, uint32_t* w, uint32_t* h) { *w = Self(p)->width; *h = Self(p)->height; return true; }
bool GuiCanResize(const clap_plugin_t*) { return true; }
bool GuiHints(const clap_plugin_t*, clap_gui_resize_hints_t* h) { std::memset(h, 0, sizeof(*h)); h->can_resize_horizontally = h->can_resize_vertically = true; return true; }
bool GuiAdjust(const clap_plugin_t*, uint32_t* w, uint32_t* h) { *w = std::max(*w, kMinWidth); *h = std::max(*h, kMinHeight); return true; }
bool GuiSetSize(const clap_plugin_t* p, uint32_t w, uint32_t h) {
  Plugin* self = Self(p);
  GuiAdjust(p, &w, &h);
  self->width = w;
  self->height = h;
  if (self->gui) self->gui->SetSize(w, h);
  return true;
}
bool GuiSetParent(const clap_plugin_t* p, const clap_window_t* w) { return Self(p)->gui && Self(p)->gui->SetParent(w->ptr); }
bool GuiTransient(const clap_plugin_t*, const clap_window_t*) { return false; }
void GuiTitle(const clap_plugin_t*, const char*) {}
bool GuiShow(const clap_plugin_t* p) { if (!Self(p)->gui) return false; Self(p)->gui->Show(true); return true; }
bool GuiHide(const clap_plugin_t* p) { if (!Self(p)->gui) return false; Self(p)->gui->Show(false); return true; }
const clap_plugin_gui_t kGui = {GuiSupported, GuiPreferred, GuiCreate, GuiDestroy, GuiScale, GuiGetSize, GuiCanResize, GuiHints,
                                GuiAdjust, GuiSetSize, GuiSetParent, GuiTransient, GuiTitle, GuiShow, GuiHide};

// --- Lebenszyklus --------------------------------------------------------------------

bool Init(const clap_plugin_t*) { return true; }
void Destroy(const clap_plugin_t* p) { delete Self(p); }
bool Activate(const clap_plugin_t* p, double rate, uint32_t, uint32_t) { Self(p)->Activate(rate); return true; }
void Deactivate(const clap_plugin_t*) {}
bool StartProcessing(const clap_plugin_t*) { return true; }
void StopProcessing(const clap_plugin_t*) {}
void Reset(const clap_plugin_t* p) { Self(p)->Reset(); }
clap_process_status Process(const clap_plugin_t* p, const clap_process_t* process) { return Self(p)->Process(process); }
const void* GetExtension(const clap_plugin_t*, const char* id) {
  if (!std::strcmp(id, CLAP_EXT_STATE)) return &kState;
  if (!std::strcmp(id, CLAP_EXT_NOTE_PORTS)) return &kNotePorts;
  if (!std::strcmp(id, CLAP_EXT_GUI) && GuiApi()) return &kGui;
  return nullptr;
}
void OnMainThread(const clap_plugin_t*) {}

const char* kFeatures[] = {CLAP_PLUGIN_FEATURE_NOTE_EFFECT, CLAP_PLUGIN_FEATURE_UTILITY, nullptr};
const clap_plugin_descriptor_t kDescriptor = {
    CLAP_VERSION_INIT, "io.github.bn6zzbf528-arch.clapi", "CLapi", "CLapi",
    "https://github.com/bn6zzbf528-arch/CLapi", "", "", CLAPI_VERSION,
    "Modulation Lab: polymetric pitch and volume curves and drum rules as notes", kFeatures};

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
}  // namespace clapi

extern "C" {
const clap_plugin_entry_t clap_entry = {CLAP_VERSION_INIT, clapi::EntryInit, clapi::EntryDeinit, clapi::EntryFactory};
}
