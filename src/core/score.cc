#include "core/score.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <locale>
#include <sstream>

namespace clapi {
namespace {
constexpr double kEps = 1e-6;
double Mod(double a, double b) { double r = std::fmod(a, b); return r < 0 ? r + b : r; }
double Clamp(double v, double a, double b) { return v < a ? a : (v > b ? b : v); }
double CurveK(double c) { return std::exp(c * 1.6); }
double Rise(double u, double c) { return std::pow(Clamp(u, 0, 1), CurveK(c)); }
double Fall(double u, double c) { return std::pow(1 - Clamp(u, 0, 1), CurveK(c)); }
}  // namespace

double Layer::At(double t) const {
  double p = Mod(t, length);
  if (steps) p = std::floor(p / unit + 1e-7) * unit;
  const size_t n = values.size();
  const double x = Mod(p / length * static_cast<double>(n), static_cast<double>(n));
  const size_t i = std::min(static_cast<size_t>(x), n - 1);
  const double f = x - static_cast<double>(i);
  return values[i] * (1 - f) + values[(i + 1) % n] * f;
}

std::unique_ptr<Score> Score::Parse(const std::string& text) {
  std::unique_ptr<Score> s(new Score);
  std::istringstream lines(text);
  std::string line, word;
  bool complete = false;
  int version = 0;
  while (!complete && std::getline(lines, line)) {
    std::istringstream in(line);
    in.imbue(std::locale::classic());   // Dezimalpunkt, egal welche Sprache das System hat
    if (!(in >> word)) continue;
    if (word == "clapi") {
      in >> version;
    } else if (word == "out") {
      in >> word;
      s->output = word == "drums" ? Output::kDrums : Output::kCurves;
    } else if (word == "fmt") {
      in >> word;
      s->mpe = word == "mpe";
    } else if (word == "vol") {
      int v = 1;
      in >> v;
      s->volume_curve = v != 0;
    } else if (word == "base") {
      in >> s->base;
    } else if (word == "glide") {
      in >> s->glide_ms >> s->overshoot;
      s->glide_ms = Clamp(s->glide_ms, 0, 2000);
      s->overshoot = Clamp(s->overshoot, 0, 1);
    } else if (word == "layer") {       // Laengen kommen in Dritteln, damit Triolen exakt bleiben
      Layer l;
      int steps = 0;
      size_t n = 0;
      in >> l.length >> l.unit >> l.depth >> steps >> n;
      if (!in || n < 1 || n > 65536 || l.length <= 0 || l.unit <= 0) return nullptr;
      l.length /= 3;
      l.unit /= 3;
      l.steps = steps != 0;
      l.values.resize(n);
      for (float& v : l.values) in >> v;
      if (!in) return nullptr;
      s->layers.push_back(std::move(l));
    } else if (word == "amp") {
      in >> s->amp_length >> s->smooth_rise >> s->smooth_fall;
      s->amp_length /= 3;
    } else if (word == "perc" || word == "hold") {
      Event e;
      e.hold = word == "hold";
      in >> e.s >> e.e >> e.level;
      if (e.hold) in >> e.A >> e.D; else in >> e.r;
      in >> e.ca >> e.cd;
      if (!in || !(e.e > e.s)) return nullptr;
      s->events.push_back(e);
    } else if (word == "drum") {
      in >> s->drum_length;
    } else if (word == "hit") {
      Hit h;
      in >> h.pos >> h.key >> h.velocity >> h.length;
      if (!in) return nullptr;
      s->hits.push_back(h);
    } else if (word == "end") {
      complete = true;
    }                                    // unbekannte Zeilen: aus einer neueren Version, ueberspringen
  }
  if (!complete || version < 1 || !(s->amp_length > 0) || !(s->drum_length > 0)) return nullptr;
  s->Prepare();
  return s;
}

void Score::Prepare() {
  std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.s < b.s; });
  for (Event& h : events) {
    if (!h.hold) continue;
    for (size_t i = 0; i < events.size(); ++i) {
      const Event& p = events[i];
      if (p.hold || p.s > h.s + kEps || h.s >= p.Peak()) continue;
      if (h.perc < 0 || p.Peak() > events[h.perc].Peak()) h.perc = static_cast<int>(i);
    }
  }
  for (Hit& h : hits) h.pos = Mod(h.pos, drum_length);
  std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.pos < b.pos; });

  auto add = [this](double t) { if (starts_.empty() || t > starts_.back() + kEps) starts_.push_back(t); };
  if (output == Output::kCurves) { for (const Event& e : events) add(e.s); }
  else { for (const Hit& h : hits) add(h.pos); }
}

double Score::PitchAt(double t) const {
  double v = base;
  for (const Layer& l : layers) v += l.depth * l.At(t);
  return v;
}

double Score::EventRaw(const Event& ev, double t) const {
  if (t <= ev.s || t >= ev.e) return 0;
  const double pk = ev.Peak();
  if (!ev.hold)
    return t < pk ? ev.level * Rise((t - ev.s) / (pk - ev.s), ev.ca)
                  : ev.level * Fall((t - pk) / (ev.e - pk), ev.cd);
  if (t < pk) return ev.level * Rise((t - ev.s) / ev.A, ev.ca);
  const double d = ev.e - ev.D;
  return t < d ? ev.level : ev.level * Fall((t - d) / ev.D, ev.cd);
}

double Score::EventValue(const Event& ev, double t) const {
  if (t <= ev.s || t >= ev.e) return 0;
  if (ev.perc >= 0 && t < ev.e - ev.D) {
    const Event& p = events[ev.perc];
    const double pk = p.Peak();
    if (t >= pk) return ev.level;
    return p.level >= ev.level ? std::min(ev.level, EventRaw(p, t))
                               : ev.level * Rise((t - p.s) / (pk - p.s), p.ca);
  }
  return EventRaw(ev, t);
}

double Score::VolumeAt(double t) const {
  const double u = Mod(t, amp_length), dt = .01;
  double r = 0, rd = 0;
  for (double x : {u + amp_length, u}) {
    for (const Event& ev : events) {
      if (x <= ev.s || x >= ev.e) continue;
      const double v = EventValue(ev, x);
      if (v <= 0) continue;
      const double vd = EventValue(ev, x + dt) - v;
      if (r <= 0) { r = v; rd = vd; continue; }
      const double k = ((rd + vd) > 0 ? smooth_rise : smooth_fall) * std::min(1.0, 2 * std::min(r, v));
      if (k < 1e-4) { if (v > r) { r = v; rd = vd; } continue; }
      const double h = Clamp(.5 + .5 * (r - v) / k, 0, 1);
      const double nr = v + (r - v) * h + k * h * (1 - h);
      rd = r >= v ? rd : vd;
      r = nr;
    }
  }
  return std::min(r, 1.5);
}

double Score::LevelAtStart(double t) const {
  const double u = Mod(t + kEps, amp_length) - kEps;
  double l = 0;
  for (const Event& ev : events) if (std::fabs(ev.s - u) < 1e-4) l = std::max(l, ev.level);
  return l;
}

double Score::NextStart(double after) const {
  if (starts_.empty()) return std::numeric_limits<double>::infinity();
  const double len = Cycle();
  double base_pos = std::floor(after / len) * len;
  for (int k = 0; k < 3; ++k, base_pos += len) {
    auto it = std::upper_bound(starts_.begin(), starts_.end(), after - base_pos);
    if (it != starts_.end()) return base_pos + *it;
  }
  return std::numeric_limits<double>::infinity();
}

double Score::CoveredUntil(double t) const {
  const double u0 = Mod(t + kEps, amp_length), offset = t + kEps - u0;
  double x = u0;
  bool grew = true;
  while (grew && x < u0 + amp_length) {
    grew = false;
    for (const Event& ev : events)
      for (double k : {-amp_length, 0.0, amp_length})
        if (ev.s + k <= x + kEps && ev.e + k > x + kEps) { x = ev.e + k; grew = true; }
  }
  return grew || x > u0 ? offset + x : t;
}

}  // namespace clapi
