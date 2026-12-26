// CLapi - eine winzige "DAW" fuer die Tests.
#pragma once
#include <clap/clap.h>
#include <dlfcn.h>
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

struct MiniHost {
  clap_host_t host{};
  const clap_plugin_entry_t* entry = nullptr;
  const clap_plugin_t* plugin = nullptr;
  bool dirty = false;

  static const void* GetExtension(const clap_host_t*, const char* id) {
    static const clap_host_state_t state = {[](const clap_host_t* h) { static_cast<MiniHost*>(h->host_data)->dirty = true; }};
    return std::strcmp(id, CLAP_EXT_STATE) ? nullptr : &state;
  }

  bool Load(const char* path) {
#ifdef __APPLE__   // auf dem Mac als Bundle laden, so wie Bitwig es tut
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, reinterpret_cast<const UInt8*>(path), std::strlen(path), true);
    CFBundleRef bundle = CFBundleCreate(kCFAllocatorDefault, url);
    if (!bundle) { std::printf("FEHLER: Bundle nicht erkannt\n"); return false; }
    CFErrorRef err = nullptr;
    if (!CFBundleLoadExecutableAndReturnError(bundle, &err)) {
      char buf[1024] = "?";
      CFStringRef d = err ? CFCopyDescription(err) : nullptr;
      if (d) CFStringGetCString(d, buf, sizeof(buf), kCFStringEncodingUTF8);
      std::printf("FEHLER beim Laden: %s\n", buf);
      return false;
    }
    entry = static_cast<const clap_plugin_entry_t*>(CFBundleGetDataPointerForName(bundle, CFSTR("clap_entry")));
#else
    void* lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) { std::printf("FEHLER beim Laden: %s\n", dlerror()); return false; }
    entry = static_cast<const clap_plugin_entry_t*>(dlsym(lib, "clap_entry"));
#endif
    if (!entry || !entry->init(path)) { std::printf("FEHLER: kein clap_entry\n"); return false; }
    host = {CLAP_VERSION_INIT, this, "MiniHost", "CLapi", "", "1", GetExtension,
            [](const clap_host_t*) {}, [](const clap_host_t*) {}, [](const clap_host_t*) {}};
    auto* f = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
    if (!f || f->get_plugin_count(f) != 1) return false;
    plugin = f->create_plugin(f, &host, f->get_plugin_descriptor(f, 0)->id);
    return plugin && plugin->init(plugin);
  }
  template <class T> const T* Ext(const char* id) const { return static_cast<const T*>(plugin->get_extension(plugin, id)); }

  std::string Save() const {
    std::string out;
    clap_ostream_t s{&out, [](const clap_ostream_t* st, const void* b, uint64_t n) -> int64_t {
      n = n > 1000 ? 1000 : n;    // haeppchenweise, wie es echte Hosts tun duerfen
      static_cast<std::string*>(st->ctx)->append(static_cast<const char*>(b), n);
      return static_cast<int64_t>(n);
    }};
    return Ext<clap_plugin_state_t>(CLAP_EXT_STATE)->save(plugin, &s) ? out : std::string();
  }
  bool Restore(const std::string& data) const {
    struct Src { const std::string* d; size_t pos; } src{&data, 0};
    clap_istream_t s{&src, [](const clap_istream_t* st, void* b, uint64_t n) -> int64_t {
      Src* x = static_cast<Src*>(st->ctx);
      size_t k = x->d->size() - x->pos;
      k = k > n ? n : k;
      k = k > 777 ? 777 : k;
      std::memcpy(b, x->d->data() + x->pos, k);
      x->pos += k;
      return static_cast<int64_t>(k);
    }};
    return Ext<clap_plugin_state_t>(CLAP_EXT_STATE)->load(plugin, &s);
  }
  static std::string MakeState(const std::string& score, const std::string& ui) {
    std::string d = "CLPI";
    auto u32 = [&d](uint32_t v) { d.append(reinterpret_cast<const char*>(&v), 4); };
    u32(1); u32(static_cast<uint32_t>(score.size())); d += score; u32(static_cast<uint32_t>(ui.size())); d += ui;
    return d;
  }

  // Ein Block; Ereignisse kommen als Rohdaten zurueck
  std::vector<std::vector<char>> in, out;
  void Process(double beats, bool playing, double tempo, uint32_t frames) {
    clap_event_transport_t t{};
    t.header = {sizeof(t), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0};
    t.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | (playing ? CLAP_TRANSPORT_IS_PLAYING : 0);
    t.tempo = tempo;
    t.song_pos_beats = static_cast<clap_beattime>(beats * CLAP_BEATTIME_FACTOR);
    clap_input_events_t ie{this, [](const clap_input_events_t* l) { return static_cast<uint32_t>(static_cast<MiniHost*>(l->ctx)->in.size()); },
                           [](const clap_input_events_t* l, uint32_t i) { return reinterpret_cast<const clap_event_header_t*>(static_cast<MiniHost*>(l->ctx)->in[i].data()); }};
    clap_output_events_t oe{this, [](const clap_output_events_t* l, const clap_event_header_t* e) {
      const char* p = reinterpret_cast<const char*>(e);
      static_cast<MiniHost*>(l->ctx)->out.emplace_back(p, p + e->size);
      return true;
    }};
    clap_process_t p{};
    p.steady_time = -1;
    p.frames_count = frames;
    p.transport = &t;
    p.in_events = &ie;
    p.out_events = &oe;
    out.clear();
    plugin->process(plugin, &p);
    in.clear();
  }
};
