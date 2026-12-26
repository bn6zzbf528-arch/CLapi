// CLapi - laedt das fertige Plugin und laesst es wie in einer DAW spielen.
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>

#include "mini_host.h"

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { ++failures; std::printf("FEHLER Zeile %d: %s  ", __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static std::string File(const std::string& n) {
  std::ifstream f(std::string(CLAPI_TEST_DIR) + "/" + n);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
static void Set(std::string* s, const std::string& a, const std::string& b) { s->replace(s->find(a), a.size(), b); }

struct Count { int on = 0, off = 0, tune = 0, vol = 0, midi = 0, bend = 0, press = 0; };

static Count Tally(const MiniHost& h, std::map<int, int>* open, uint32_t frames) {
  Count c;
  uint32_t last = 0;
  for (const auto& raw : h.out) {
    auto* e = reinterpret_cast<const clap_event_header_t*>(raw.data());
    CHECK(e->time >= last && e->time < frames, "Zeit %u", e->time);
    last = e->time;
    if (e->type == CLAP_EVENT_NOTE_ON) { ++c.on; ++(*open)[reinterpret_cast<const clap_event_note_t*>(e)->note_id]; }
    if (e->type == CLAP_EVENT_NOTE_OFF) { ++c.off; --(*open)[reinterpret_cast<const clap_event_note_t*>(e)->note_id]; }
    if (e->type == CLAP_EVENT_NOTE_EXPRESSION) {
      auto* x = reinterpret_cast<const clap_event_note_expression_t*>(e);
      CHECK((*open)[x->note_id] == 1, "Ausdruck ohne Note %d", x->note_id);
      if (x->expression_id == CLAP_NOTE_EXPRESSION_TUNING) ++c.tune; else ++c.vol;
      CHECK(std::isfinite(x->value), "Wert");
    }
    if (e->type == CLAP_EVENT_MIDI) {
      auto* m = reinterpret_cast<const clap_event_midi_t*>(e);
      ++c.midi;
      const int kind = m->data[0] & 0xF0, key = 1000 + (m->data[0] & 15) * 128 + m->data[1];
      CHECK((m->data[0] & 15) != 0, "MPE-Hauptkanal benutzt");
      if (kind == 0x90) { ++c.on; ++(*open)[key]; }
      if (kind == 0x80) { ++c.off; --(*open)[key]; }
      if (kind == 0xE0) ++c.bend;
      if (kind == 0xD0) ++c.press;
    }
  }
  return c;
}

static Count Play(MiniHost& h, double beats, double from = 0) {
  std::map<int, int> open;
  Count sum;
  const double inc = 512 / 48000.0 * 2;   // 120 BPM
  auto add = [&](const Count& c) { sum.on += c.on; sum.off += c.off; sum.tune += c.tune; sum.vol += c.vol; sum.midi += c.midi; sum.bend += c.bend; sum.press += c.press; };
  for (double b = from; b < from + beats; b += inc) { h.Process(b, true, 120, 512); add(Tally(h, &open, 512)); }
  h.Process(from + beats, false, 120, 512);
  add(Tally(h, &open, 512));
  for (auto& o : open) CHECK(o.second == 0, "Note %d haengt", o.first);
  return sum;
}

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  MiniHost h;
  if (!h.Load(argv[1])) return 1;
  std::printf("%s %s geladen\n", h.plugin->desc->name, h.plugin->desc->version);
  CHECK(h.plugin->activate(h.plugin, 48000, 32, 4096), "activate");
  h.plugin->start_processing(h.plugin);

  Count c = Play(h, 4);
  CHECK(c.on == 0, "leeres Plugin spielt");

  const std::string score = File("score_default.txt"), ui = "{\"name\":\"M\xC3\xBCller\"}";
  CHECK(h.Restore(MiniHost::MakeState(score, ui)), "Laden");
  CHECK(h.Save() == MiniHost::MakeState(score, ui), "Speichern gibt nicht dasselbe zurueck");
  c = Play(h, 16);
  std::printf("Kurven, 4 Takte:  %d Noten, %d Tuning, %d Volume\n", c.on, c.tune, c.vol);
  CHECK(c.on == 14 && c.off == 14, "%d an, %d aus", c.on, c.off);
  CHECK(c.tune > 500 && c.vol > 500 && c.midi == 0, "Ausdruck");

  std::string s = score;
  Set(&s, "vol 1", "vol 0");
  h.Restore(MiniHost::MakeState(s, ui));
  c = Play(h, 16);
  CHECK(c.on == 14 && c.vol == 0 && c.tune > 500, "ohne Volume-Kurve");

  s = score;
  Set(&s, "fmt clap", "fmt mpe");
  h.Restore(MiniHost::MakeState(s, ui));
  c = Play(h, 16);
  std::printf("MPE, 4 Takte:     %d Noten, %d Pitch Bend, %d Pressure\n", c.on, c.bend, c.press);
  CHECK(c.on == 14 && c.off == 14 && c.bend > 500 && c.press > 300 && c.tune == 0, "MPE");

  h.Restore(MiniHost::MakeState(File("score_drums.txt"), ui));
  c = Play(h, 16, 64);
  std::printf("Drums, 4 Takte:   %d Noten\n", c.on);
  CHECK(c.on > 40 && c.on == c.off && c.tune == 0, "Drums");

  {  // eingehende Noten laufen durch
    clap_event_note_t n{};
    n.header = {sizeof(n), 100, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_NOTE_ON, 0};
    n.key = 64;
    n.velocity = .5;
    n.note_id = 7;
    const char* p = reinterpret_cast<const char*>(&n);
    h.in.emplace_back(p, p + sizeof(n));
    h.Process(0, false, 120, 512);
    CHECK(h.out.size() == 1 && reinterpret_cast<clap_event_note_t*>(h.out[0].data())->key == 64, "Durchleiten");
  }

  const std::string keep = h.Save();
  CHECK(!h.Restore("Unsinn"), "Unsinn angenommen");
  CHECK(!h.Restore(MiniHost::MakeState("clapi 1\nkaputt", ui)), "kaputte Partitur angenommen");
  CHECK(h.Save() == keep, "kaputte Daten haben das Projekt veraendert");

  h.plugin->stop_processing(h.plugin);
  h.plugin->deactivate(h.plugin);
  h.plugin->destroy(h.plugin);
  h.entry->deinit();
  std::printf(failures ? "%d Fehler\n" : "Alles in Ordnung\n", failures);
  return failures ? 1 : 0;
}
