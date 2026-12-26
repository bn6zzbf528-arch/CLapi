// CLapi - Tests ohne DAW: rechnet der Kern dasselbe wie die Oberflaeche,
// und kommen die Noten zur richtigen Zeit?
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "core/player.h"
#include "core/score.h"

using namespace clapi;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FEHLER %s:%d  %s  ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static std::string Load(const std::string& name) {
  std::ifstream f(std::string(CLAPI_TEST_DIR) + "/" + name);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

struct Rec { uint64_t frame; char kind; int32_t id; int key; double a, b, vel; };
struct Recorder : Sink {
  uint64_t base = 0;
  std::vector<Rec> ev;
  void NoteOn(uint32_t f, int32_t id, int k, double v, double t, double vol) override { ev.push_back({base + f, 'N', id, k, t, vol, v}); }
  void NoteOff(uint32_t f, int32_t id, int k) override { ev.push_back({base + f, 'F', id, k, 0, 0, 0}); }
  void Tuning(uint32_t f, int32_t id, int k, double s) override { ev.push_back({base + f, 'T', id, k, s, 0, 0}); }
  void Volume(uint32_t f, int32_t id, int k, double v) override { ev.push_back({base + f, 'V', id, k, v, 0, 0}); }
};

static const double kRate = 48000, kBpm = 120, kInc = kBpm / 15 / kRate;   // Sechzehntel pro Sample

static void Run(Player& p, Recorder& r, double from, double to, uint32_t block) {
  double pos = from;
  while (pos < to) { p.Play(pos, kInc, 0, block, r); r.base += block; pos += block * kInc; }
}

static void Compare(const char* name) {
  const std::string text = Load(name);
  auto s = Score::Parse(text);
  CHECK(s, "%s nicht lesbar", name);
  if (!s) return;
  std::istringstream in(text.substr(text.find("#check") + 7));
  double t, pitch, vol, dp = 0, dv = 0;
  int n = 0;
  while (in >> t >> pitch >> vol) {
    dp = std::max(dp, std::fabs(s->PitchAt(t) - pitch));
    dv = std::max(dv, std::fabs(s->VolumeAt(t) - vol));
    ++n;
  }
  CHECK(n == 400, "%s: %d Pruefpunkte", name, n);
  CHECK(dp < 2e-3, "%s: Tonhoehe weicht %g ab", name, dp);
  CHECK(dv < 1e-4, "%s: Lautstaerke weicht %g ab", name, dv);
  std::printf("%-20s max. Abweichung Tonhoehe %.1e, Lautstaerke %.1e\n", name, dp, dv);
}

static void Pairs(const Recorder& r, const char* what) {   // jede Note endet genau einmal, Ausdruck nur waehrend sie klingt
  std::map<int32_t, int> open;
  uint64_t last = 0;
  for (const Rec& e : r.ev) {
    CHECK(e.frame >= last, "%s: Reihenfolge", what);
    last = e.frame;
    if (e.kind == 'N') { CHECK(!open.count(e.id), "%s: doppelt", what); open[e.id] = e.key; }
    else { CHECK(open.count(e.id) && open[e.id] == e.key, "%s: %c ohne Note", what, e.kind); if (e.kind == 'F') open.erase(e.id); }
  }
  CHECK(open.empty(), "%s: %zu Noten haengen", what, open.size());
}

int main() {
  Compare("score_default.txt");
  Compare("score_odd.txt");
  Compare("score_drums.txt");

  auto s = Score::Parse(Load("score_default.txt"));
  if (!s) return 1;

  // Anschlaege: jeder Start im Zyklus, sample-genau, unabhaengig von der Blockgroesse
  std::vector<uint64_t> ref;
  for (uint32_t block : {64u, 441u, 1024u}) {
    Player p; p.SetSampleRate(kRate); p.SetScore(s.get());
    Recorder r;
    Run(p, r, 0, 128, block);
    p.Stop(0, r);
    Pairs(r, "Kurven");
    std::vector<uint64_t> on;
    for (const Rec& e : r.ev) if (e.kind == 'N') on.push_back(e.frame);
    std::vector<double> want;
    for (double t = -1; (t = s->NextStart(t)) < 128;) want.push_back(t);
    CHECK(on.size() >= want.size(), "nur %zu von %zu Noten", on.size(), want.size());
    for (size_t i = 0; i < want.size() && i < on.size(); ++i)
      CHECK(std::fabs(on[i] - want[i] / kInc) <= 1.01, "Note %zu bei %llu statt %.1f", i, (unsigned long long)on[i], want[i] / kInc);
    on.resize(want.size());
    if (ref.empty()) ref = on; else CHECK(ref == on, "Blockgroesse %u verschiebt Noten", block);
  }

  {  // Der Ausdruck folgt der Kurve: Taste + Tuning = Linie, Volume = Kurve
    s->glide_ms = 0;
    Player p; p.SetSampleRate(kRate); p.SetScore(s.get());
    Recorder r;
    Run(p, r, 0, 64, 256);
    double worst_t = 0, worst_v = 0;
    for (const Rec& e : r.ev) {
      const double t = e.frame * kInc;
      if (e.kind == 'T') worst_t = std::max(worst_t, std::fabs(e.key + e.a - s->PitchAt(t)));
      if (e.kind == 'V') worst_v = std::max(worst_v, std::fabs(e.a - s->VolumeAt(t)));
    }
    CHECK(worst_t < .02, "Tuning %g daneben", worst_t);
    CHECK(worst_v < 1e-6, "Volume %g daneben", worst_v);
    size_t n = r.ev.size();
    std::printf("Ausdruckspunkte pro Sekunde: %.0f\n", n / (64 * .125));
    s->glide_ms = 40;
  }

  {  // Traegheit bleibt stabil, auch extrem eingestellt
    for (double g : {1.0, 40.0, 400.0}) for (double o : {0.0, 1.0}) {
      s->glide_ms = g; s->overshoot = o;
      Player p; p.SetSampleRate(kRate); p.SetScore(s.get());
      Recorder r;
      Run(p, r, 0, 64, 512);
      double m = 0;
      for (const Rec& e : r.ev) if (e.kind == 'T') m = std::max(m, std::fabs(e.a));
      CHECK(m < 60 && std::isfinite(m), "glide %g over %g: %g", g, o, m);
    }
    s->glide_ms = 40; s->overshoot = .25;
  }

  {  // Sprung (Loop in der DAW) und Stopp hinterlassen keine haengenden Noten
    Player p; p.SetSampleRate(kRate); p.SetScore(s.get());
    Recorder r;
    Run(p, r, 10, 20, 256); Run(p, r, 10, 20, 256); Run(p, r, 3, 5, 256);
    p.Stop(0, r);
    Pairs(r, "Sprung");
  }

  {  // Vorzaehler: negative Position
    Player p; p.SetSampleRate(kRate); p.SetScore(s.get());
    Recorder r;
    Run(p, r, -8, 1, 256);
    p.Stop(0, r);
    Pairs(r, "Vorzaehler");
  }

  {  // Partitur waehrend des Spielens tauschen: nichts nachholen, nichts haengen lassen
    auto s2 = Score::Parse(Load("score_odd.txt")), s3 = Score::Parse(Load("score_drums.txt"));
    Player p; p.SetSampleRate(kRate); p.SetScore(s.get());
    Recorder r;
    Run(p, r, 0, 20, 256);
    double at = p.position();
    size_t before = r.ev.size();
    p.SetScore(s2.get());
    p.Play(at, kInc, 0, 64, r); r.base += 64;
    int on = 0;
    for (size_t i = before; i < r.ev.size(); ++i) on += r.ev[i].kind == 'N';
    CHECK(on <= 1, "%d Noten nachgeholt", on);
    Run(p, r, p.position(), 40, 256);
    p.SetScore(s3.get());
    Run(p, r, p.position(), 60, 256);
    p.SetScore(s.get());
    Run(p, r, p.position(), 80, 256);
    p.Stop(0, r);
    Pairs(r, "Tausch");
  }

  {  // Drums: gleiche Anzahl wie in der Partitur
    auto d = Score::Parse(Load("score_drums.txt"));
    Player p; p.SetSampleRate(kRate); p.SetScore(d.get());
    Recorder r;
    Run(p, r, 0, 64 - 256 * kInc, 256);
    p.Stop(0, r);
    Pairs(r, "Drums");
    size_t on = 0;
    for (const Rec& e : r.ev) on += e.kind == 'N';
    CHECK(on == d->hits.size(), "%zu statt %zu Schlaege", on, d->hits.size());
  }

  CHECK(!Score::Parse(""), "leer");
  CHECK(!Score::Parse("clapi 1\nlayer 3 0 1 0 2 1 1\nend"), "Schrittweite 0");
  CHECK(!Score::Parse("clapi 1\nlayer 48 12 1 0 5 1 2\nend"), "zu wenig Werte");
  CHECK(!Score::Parse("clapi 1\nbase 48\n"), "abgeschnitten");

  std::printf(failures ? "%d Fehler\n" : "Alles in Ordnung\n", failures);
  return failures ? 1 : 0;
}
