#include "core/pattern.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace rules {

int ChangeVelocity(int vel, const Rule& r, const Options& o) {
  if (!r.amount) return vel;
  const double v = r.relative ? vel * (1 + r.amount / 100.0) : vel + r.amount;
  return std::min(127, std::max(std::max(1, o.lowest), static_cast<int>(std::lround(v))));
}

Result Run(const Pattern& p, const Options& o) {
  Result res;
  for (int pad = 0; pad < kPads; ++pad) {
    res.lane[pad].resize(p.steps);
    for (int i = 0; i < p.steps; ++i) res.lane[pad][i].own = p.base[pad][i];
  }
  // Erst nimmt jede Lane fuer sich ihre Regeln von oben nach unten durch, die
  // Gaeste kommen danach: so kann keine Regel eine andere Lane anstossen.
  struct Move { int pad, step; Guest g; bool mute; };
  std::vector<Move> moves;
  for (int pad = 0; pad < kPads; ++pad) {
    std::vector<char> taken(p.steps, 0);
    for (const Rule& r : p.rules[pad]) {
      if (r.off) continue;
      int n = 0;
      const int every = std::max(1, r.every);
      for (int i = 0; i < p.steps; ++i) {
        Cell& c = res.lane[pad][i];
        const bool countable = c.own.vel && !taken[i] && !(c.own.settled && o.settled == 1);
        if (!r.steps && !countable) continue;
        ++n;
        if (n < r.start || (n - r.start) % every) continue;
        if (!countable) continue;
        c.touched.push_back(r.id);
        const bool leaves = r.act == Rule::Act::kMute || (r.target >= 0 && r.target != pad);
        const int v = ChangeVelocity(c.own.vel, r, o);
        if (!leaves) {
          c.own.vel = v;
          if (o.changed == 1) taken[i] = 1;
          continue;
        }
        c.ghost = c.own.vel;
        if (r.act != Rule::Act::kMute && r.target < kPads) moves.push_back({r.target, i, {r.id, v, c.own.dur}, r.mute});
        c.own.vel = 0;
      }
    }
  }
  for (const Move& m : moves) {
    Cell& c = res.lane[m.pad][m.step];
    c.guests.push_back(m.g);
    if (m.mute) continue;
    if (c.heard < 0 || m.g.vel > c.guests[c.heard].vel) c.heard = static_cast<int>(c.guests.size()) - 1;
  }
  for (auto& lane : res.lane)
    for (Cell& c : lane) {
      if (c.heard >= 0 && c.own.vel) {
        const bool own = o.seat == 2 || (o.seat == 0 && c.own.vel > c.guests[c.heard].vel);
        if (own) c.heard = -1;
      }
      if (c.heard >= 0) { c.out.vel = c.guests[c.heard].vel; c.out.dur = c.guests[c.heard].dur; c.out.settled = true; }
      else c.out = c.own;
    }
  return res;
}

void Apply(Pattern* p, int pad, int rule_id, const Options& o) {
  auto& mine = p->rules[pad];
  const auto it = std::find_if(mine.begin(), mine.end(), [&](const Rule& r) { return r.id == rule_id; });
  if (it == mine.end() || it->off) return;
  std::vector<Rule> now, later;
  for (auto r = mine.begin(); r != mine.end(); ++r) {
    const bool bake = r == it || (o.apply == 0 && r < it && !r->off);
    (bake ? now : later).push_back(*r);
  }
  Pattern only;
  only.steps = p->steps;
  only.base = p->base;
  only.rules[pad] = now;
  const Result res = Run(only, o);
  for (int l = 0; l < kPads; ++l)
    for (int i = 0; i < p->steps; ++i) p->base[l][i] = res.lane[l][i].out;
  mine = later;
}

void Resize(Pattern* p, const Pattern& original, int steps, const Options& o) {
  steps = std::min(kMaxSteps, std::max(2, steps));
  for (int l = 0; l < kPads; ++l)
    for (int i = 0; i < kMaxSteps; ++i)
      p->base[l][i] = i < original.steps ? original.base[l][i] : i < steps && o.grow == 0 ? original.base[l][i % original.steps] : Note();
  p->steps = steps;
}

std::string Write(const Pattern& p) {
  std::string s;
  char b[160];
  for (int l = 0; l < kPads; ++l) {
    for (int i = 0; i < p.steps; ++i) {
      const Note& n = p.base[l][i];
      if (!n.vel) continue;
      std::snprintf(b, sizeof(b), "note %d %d %d %d %d\n", l, i, n.vel, static_cast<int>(std::lround(n.dur * 10000)), n.settled ? 1 : 0);
      s += b;
    }
    for (const Rule& r : p.rules[l]) {
      std::snprintf(b, sizeof(b), "rule %d %d %d %d %d %d %d %d %d %d %d\n", l, r.id, r.steps ? 1 : 0, r.every, r.start,
                    r.act == Rule::Act::kMute ? 1 : 0, r.amount, r.target, r.off ? 1 : 0, r.mute ? 1 : 0, r.relative ? 1 : 0);
      s += b;
    }
  }
  return s;
}

bool ReadLine(Pattern* p, const std::string& line) {
  std::istringstream in(line);
  std::string kind;
  int l = -1;
  in >> kind >> l;
  if (!in || l < 0 || l >= kPads) return false;
  if (kind == "note") {
    int i, vel, dur, settled;
    if (!(in >> i >> vel >> dur >> settled) || i < 0 || i >= kMaxSteps) return false;
    p->base[l][i] = Note{std::min(127, std::max(0, vel)), std::max(1, dur) / 10000.f, settled != 0};
    return true;
  }
  if (kind == "rule") {
    Rule r;
    int steps, act, off, mute;
    if (!(in >> r.id >> steps >> r.every >> r.start >> act >> r.amount >> r.target >> off >> mute)) return false;
    if (p->rules[l].size() >= static_cast<size_t>(kMaxRules)) return false;
    int relative = 0;
    if (in >> relative) r.relative = relative != 0;
    r.steps = steps != 0;
    r.every = std::min(16, std::max(1, r.every));
    r.start = std::min(r.every, std::max(1, r.start));
    r.act = act ? Rule::Act::kMute : Rule::Act::kVelocity;
    r.amount = std::min(100, std::max(-100, r.amount));
    if (r.target < -1 || r.target >= kPads) r.target = -1;
    r.off = off != 0;
    r.mute = mute != 0;
    p->rules[l].push_back(r);
    return true;
  }
  return false;
}

}  // namespace rules
