#include "core/document.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace rules {
namespace {

// So lange muss es nach einer eigenen Aenderung bzw. einer Meldung ruhig sein,
// bevor ein Unterschied als "von Hand gemalt" gilt. Dazwischen koennen es noch
// die Echos eigener Schreibbefehle sein.
constexpr double kAfterWrite = 300, kAfterReport = 90, kLost = 1200;

std::string Rest(std::istringstream& in) {
  std::string s;
  std::getline(in, s);
  return s.empty() || s[0] != ' ' ? s : s.substr(1);
}
std::string Lower(std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
size_t Letters(const std::string& s) { size_t n = 0; for (unsigned char c : s) n += (c & 0xC0) != 0x80; return n; }
std::string Cut(const std::string& s, size_t letters) {
  size_t i = 0;
  for (; i < s.size(); ++i) if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80 && letters-- == 0) break;
  return s.substr(0, i);
}
std::vector<std::string> Words(const std::string& s) {
  std::vector<std::string> w(1);
  for (char c : s) { if (c == ' ' || c == '_') { if (!w.back().empty()) w.emplace_back(); } else w.back() += c; }
  if (w.back().empty()) w.pop_back();
  return w;
}
std::string Join(const std::vector<std::string>& w, size_t from = 0) {
  std::string s;
  for (size_t i = from; i < w.size(); ++i) s += (i > from ? " " : "") + w[i];
  return s;
}

}  // namespace

std::array<std::string, kPads> ShortNames(const std::array<Pad, kPads>& pads, size_t limit) {
  static const char* const kShort[][2] = {{"hihat", "HH"}, {"hi-hat", "HH"}, {"closed", "Cl"}, {"open", "Op"},
                                          {"pedal", "Ped"}, {"medium", "Med"}, {"cymbal", "Cym"}, {"percussion", "Perc"}};
  std::array<std::vector<std::string>, kPads> words;
  std::map<std::string, int> first;
  int used = 0;
  for (int i = 0; i < kPads; ++i) {
    std::string n = pads[i].exists ? pads[i].name : "";
    const size_t dot = n.rfind('.');
    if (dot != std::string::npos) { const std::string e = Lower(n.substr(dot)); if (e == ".wav" || e == ".aif" || e == ".aiff" || e == ".flac" || e == ".mp3") n.resize(dot); }
    words[i] = Words(n);
    if (!words[i].empty()) { ++used; ++first[Lower(words[i][0])]; }
  }
  std::array<std::string, kPads> out;
  for (int i = 0; i < kPads; ++i) {
    std::vector<std::string> w = words[i];
    if (w.size() > 1 && used >= 4 && first[Lower(w[0])] > used * .6) w.erase(w.begin());
    for (auto& k : kShort) {
      if (Letters(Join(w)) <= limit) break;
      for (auto& x : w) if (Lower(x) == k[0]) x = k[1];
    }
    while (w.size() > 1 && Letters(Join(w)) > limit) w.pop_back();
    out[i] = Cut(Join(w), limit);
  }
  return out;
}

bool Document::Same(const Note& a, const Note& b) {
  if (!a.vel && !b.vel) return true;
  return std::abs(a.vel - b.vel) <= (a.vel && b.vel ? 1 : 0) && std::fabs(a.dur - b.dur) < .004f;
}

void Document::Connected(bool on) {
  if (online_ == on) return;
  online_ = on;
  if (!on) {
    if (clip_ && !foreign_ && !loading_) clips_[scene_] = pattern_;
    clip_ = drums_ = loading_ = false;
    gen_ = scene_ = playing_ = -1;
    undo_.clear();
  }
  Touch();
}

Document::Where Document::where() const {
  if (!online_) return Where::kOffline;
  if (!own_track_.empty() && !track_.empty() && track_ != own_track_) return Where::kOtherTrack;
  if (clip_ && !foreign_) return Where::kReady;
  return drums_ ? Where::kNoClip : Where::kNoDrums;
}

void Document::Receive(const std::string& line, double now) {
  now_ = now;
  std::istringstream in(line);
  char kind = 0;
  in >> kind;
  switch (kind) {
    case 'H': Connected(true); return;
    case 'T': { int d = 0; in >> d; drums_ = d != 0; track_ = Rest(in); Recheck(); Touch(); return; }
    case 'P': {
      int i = -1, there = 0;
      in >> i >> there;
      if (i < 0 || i >= kPads) return;
      pads_[i].exists = there != 0;
      pads_[i].name = Rest(in);
      Names();
      return;
    }
    case 'M': {
      int n = 4, d = 4;
      if (in >> n >> d && n > 0 && d > 0) { num_ = n; den_ = d; Touch(); }
      return;
    }
    case 'B': { double b = 0; if (in >> b && b > 1) { phase_ = PlayPosition(now); phase_at_ = now; bpm_ = b; } return; }
    case 'X': {
      // Bitwig meldet nur ganze Schritte, und die mal frueher, mal spaeter. Dazwischen
      // laeuft die Position im Tempo weiter und wird sanft nachgezogen.
      int s = -1;
      in >> s;
      const double n = std::max(1, pattern_.steps), seen = s + .1;
      double off = seen - PlayPosition(now);
      off -= n * std::round(off / n);
      const bool jump = playing_ < 0 || std::fabs(off) > 1.5;
      phase_ = jump ? seen : seen - off + off * .12;
      phase_at_ = now;
      playing_ = s;
      return;
    }
    case 'O': {
      std::string key;
      int v = 0;
      if (!(in >> key >> v)) return;
      settings_[key] = v;
      Options& o = options_;
      const Options old = o;
      if (key == "lowest") o.lowest = v; else if (key == "seat") o.seat = v;
      else if (key == "apply") o.apply = v; else if (key == "settled") o.settled = v; else if (key == "changed") o.changed = v;
      else if (key == "targets") o.targets = v; else if (key == "grow") o.grow = v;
      if (old.lowest != o.lowest || old.seat != o.seat || old.settled != o.settled || old.changed != o.changed) Refresh();
      Touch();
      return;
    }
    case 'W':                                               // gleich kommt ein anderer Clip: bis dahin nichts mehr glauben
      if (clip_ && !foreign_ && !loading_) clips_[scene_] = pattern_;
      loading_ = true;
      preview_ = false;
      gen_ = -1;
      return;
    case 'C': {                                             // ein anderer Clip: ab hier folgt sein ganzer Inhalt
      int there = 0, scene = -1, gen = -1;
      in >> gen >> there >> scene;
      if (clip_ && !foreign_ && !loading_) clips_[scene_] = pattern_;
      gen_ = gen;
      clip_ = there != 0;
      scene_ = scene;
      loading_ = true;
      editing_ = preview_ = false;
      orig_steps_ = 0;
      undo_.clear();
      for (auto& l : grid_) l.fill(Slot());
      seen_beats_ = 0;
      return;
    }
    case 'L': {
      int gen = -1;
      double beats = 0;
      if (!(in >> gen >> beats) || gen != gen_) return;
      // Kommt die Laenge eines eben geoeffneten Clips erst nach seinen Noten an,
      // hat niemand gekuerzt oder verlaengert: noch einmal von vorn einlesen.
      if (clip_ && !foreign_ && !loading_ && now - arrived_at_ < 1000 && len_wrote_ < arrived_at_ && undo_.empty() && std::fabs(beats - seen_beats_) > .001) {
        if (known_) clips_[scene_] = arrived_; else clips_.erase(scene_);
        seen_beats_ = beats;
        Snapshot(now);
        return;
      }
      seen_beats_ = beats;
      len_reported_ = now;
      return;
    }
    case 'N': {
      int gen = -1, pad = -1, step = -1, vel = 0;
      float dur = 0;
      if (!(in >> gen >> pad >> step >> vel >> dur) || gen != gen_ || pad < 0 || pad >= kPads || step < 0 || step >= kMaxSteps) return;
      Slot& s = grid_[pad][step];
      s.seen = Note{vel, dur > 0 ? dur : .25f, false};
      s.reported = now;
      return;
    }
    case 'E': {
      int gen = -1;
      in >> gen;
      if (gen == gen_) { loading_ = false; Snapshot(now); }
      return;
    }
    default: return;
  }
}

// Der Clip ist vollstaendig da. Kennen wir ihn schon?
void Document::Snapshot(double now) {
  arrived_at_ = now;
  foreign_ = !own_track_.empty() && track_ != own_track_;
  if (!clip_ || foreign_) { Touch(); return; }
  Pattern fresh;
  fresh.steps = std::min(kMaxSteps, std::max(2, 2 * static_cast<int>(std::ceil(seen_beats_ * 2 - 1e-6))));
  int notes = 0;
  for (int l = 0; l < kPads; ++l) for (int i = 0; i < kMaxSteps; ++i) { fresh.base[l][i] = grid_[l][i].seen; notes += i < fresh.steps && grid_[l][i].seen.vel > 0; }

  auto differences = [&](const Pattern& p) {
    const Result r = Run(p, options_);
    int d = p.steps == fresh.steps ? 0 : 1;
    for (int l = 0; l < kPads; ++l) for (int i = 0; i < std::min(p.steps, fresh.steps); ++i) d += !Same(r.lane[l][i].out, grid_[l][i].seen);
    return d;
  };
  auto has_rules = [](const Pattern& p) { for (auto& r : p.rules) if (!r.empty()) return true; return false; };

  int from = -1;
  const auto here = clips_.find(scene_);
  // Ein paar Unterschiede: im selben Clip wurde inzwischen gemalt. Viele: hier liegt jetzt ein anderer.
  if (here != clips_.end() && differences(here->second) <= std::max(4, notes / 4)) from = scene_;
  else for (auto& c : clips_) if (has_rules(c.second) && differences(c.second) == 0) { from = c.first; break; }   // verschoben

  known_ = from >= 0;
  if (from < 0) pattern_ = fresh;
  else {
    arrived_ = clips_[from];
    pattern_ = clips_[from];
    if (from != scene_) clips_.erase(from);
    if (pattern_.steps != fresh.steps) { const Pattern o = pattern_; Resize(&pattern_, o, fresh.steps, options_); }
    result_ = Run(pattern_, options_);
    for (int l = 0; l < kPads; ++l) for (int i = 0; i < pattern_.steps; ++i)
      if (!Same(result_.lane[l][i].out, grid_[l][i].seen)) AdoptNote(l, i, grid_[l][i].seen);
  }
  clips_[scene_] = pattern_;
  for (auto& l : pattern_.rules) for (auto& r : l) next_id_ = std::max(next_id_, r.id + 1);
  for (auto& l : grid_) for (auto& s : l) s.want = s.seen;
  want_beats_ = seen_beats_;
  Refresh();
}

// Eine Note wurde in Bitwig von Hand gesetzt, geaendert oder geloescht.
void Document::AdoptNote(int pad, int step, const Note& n) {
  const Cell& c = result_.lane[pad][step];
  Note& b = pattern_.base[pad][step];
  if (!n.vel) {
    if (c.heard < 0) b = Note();                  // ein Gast laesst sich so nicht loeschen, er kommt aus seiner Regel
    return;
  }
  if (c.heard < 0 && b.vel && !c.touched.empty()) b.vel = std::min(127, std::max(1, n.vel - (c.out.vel - b.vel)));
  else b.vel = n.vel;
  b.dur = n.dur;
  b.settled = false;
}

void Document::Refresh() {
  preview_ = false;
  result_ = Run(pattern_, options_);
  Touch();
  if (!clip_ || foreign_ || loading_ || !online_) return;
  for (int l = 0; l < kPads; ++l)
    for (int i = 0; i < pattern_.steps; ++i) {
      Slot& s = grid_[l][i];
      const Note& out = result_.lane[l][i].out;
      if (Same(s.want, out)) continue;
      s.want = out;
      s.tries = 0;
      Push(l, i);
    }
}

void Document::Push(int pad, int step) {
  Slot& s = grid_[pad][step];
  s.wrote = now_;
  char b[96];
  std::snprintf(b, sizeof(b), "S %d %d %d %d %d.%04d", gen_, pad, step, s.want.vel, static_cast<int>(s.want.dur),
                static_cast<int>(std::lround((s.want.dur - std::floor(s.want.dur)) * 10000)) % 10000);
  out_.emplace_back(b);
}

void Document::SendLength() {
  len_wrote_ = now_;
  char b[64];
  const int eighths = static_cast<int>(std::lround(want_beats_ * 2));
  std::snprintf(b, sizeof(b), "L %d %d.%d", gen_, eighths / 2, eighths % 2 * 5);
  out_.emplace_back(b);
}

void Document::Tick(double now) {
  now_ = now;
  if (!clip_ || foreign_ || loading_ || !online_ || editing_) return;
  bool adopted = false;
  if (std::fabs(seen_beats_ - want_beats_) > .001) {
    if (len_reported_ > len_wrote_ && now - len_reported_ > kAfterReport && now - len_wrote_ > kAfterWrite) {
      want_beats_ = seen_beats_;
      const int steps = std::min(kMaxSteps, std::max(2, 2 * static_cast<int>(std::ceil(seen_beats_ * 2 - 1e-6))));
      if (steps != pattern_.steps) {
        const int old = pattern_.steps;
        KeepUndo(pattern_);
        const Pattern o = pattern_;
        Resize(&pattern_, o, steps, options_);
        // was in der neuen Strecke schon im Clip lag, geht vor
        for (int l = 0; l < kPads; ++l) for (int i = old; i < steps; ++i) if (grid_[l][i].seen.vel) pattern_.base[l][i] = grid_[l][i].seen;
        adopted = true;
      }
    } else if (now - len_wrote_ > kLost && len_reported_ <= len_wrote_) {
      if (++len_tries_ <= 2) SendLength(); else { want_beats_ = seen_beats_; len_tries_ = 0; }
    }
  } else len_tries_ = 0;

  Pattern before;
  bool noted = adopted;
  for (int l = 0; l < kPads; ++l)
    for (int i = 0; i < pattern_.steps; ++i) {
      Slot& s = grid_[l][i];
      if (Same(s.want, s.seen)) { s.tries = 0; continue; }
      if (s.reported > s.wrote) {
        if (now - s.reported < kAfterReport || now - s.wrote < kAfterWrite) continue;
        if (!noted) { before = pattern_; noted = true; }
        AdoptNote(l, i, s.seen);
        s.want = s.seen;
        adopted = true;
      } else if (now - s.wrote > kLost) {
        if (++s.tries <= 2) Push(l, i);           // die Aenderung ist wohl verloren gegangen
        else { s.want = s.seen; }
      }
    }
  if (adopted) { if (noted && !before.base[0].empty() && before.steps == pattern_.steps) KeepUndo(before); dirty_ = true; orig_steps_ = 0; Refresh(); }
}

std::vector<std::string> Document::TakeOutgoing() { std::vector<std::string> o; o.swap(out_); return o; }

int Document::Look(const std::string& key, int fallback) const {
  const auto it = settings_.find(key);
  return it == settings_.end() ? fallback : it->second;
}

std::string Document::LengthText() const {
  const int bar = BarSteps(), steps = pattern().steps;
  if (steps % bar == 0) return std::to_string(steps / bar) + (steps == bar ? " bar" : " bars");
  return std::to_string(steps / 2) + "/8";
}

void Document::Names() {
  const auto s = ShortNames(pads_, 11);
  for (int i = 0; i < kPads; ++i) pads_[i].label = s[i];
  Touch();
}

void Document::SetOwnTrack(const std::string& name) {
  if (name == own_track_) return;
  // Wird nur die eigene Spur umbenannt, bleibt der Clip derselbe.
  const bool same = clip_ && !foreign_ && track_ == own_track_;
  own_track_ = name;
  if (same) track_ = name;
  Recheck();
  Touch();
}

// Zeigt Bitwig gerade die Spur, auf der das Plugin sitzt?
void Document::Recheck() {
  const bool foreign = !own_track_.empty() && track_ != own_track_;
  if (!clip_ || loading_ || foreign == foreign_) return;
  if (!foreign_) clips_[scene_] = pattern_;
  Snapshot(now_);
}

void Document::KeepUndo(const Pattern& before) {
  undo_.push_back(before);
  if (undo_.size() > 200) undo_.erase(undo_.begin());
}
void Document::BeginEdit() { if (!editing_) { before_ = pattern_; editing_ = true; } }
void Document::EndEdit() {
  if (!editing_) return;
  editing_ = false;
  if (Write(before_) != Write(pattern_) || before_.steps != pattern_.steps) KeepUndo(before_);
  Touch();
}

void Document::SetNote(int pad, int step, int vel) {
  if (loading_ || where() != Where::kReady || pad < 0 || pad >= kPads || step < 0 || step >= pattern_.steps) return;
  Note& n = pattern_.base[pad][step];
  if (vel <= 0) n = Note();
  else n.vel = std::min(127, vel);
  Changed();
}
void Document::SetSteps(int steps) {
  if (loading_ || where() != Where::kReady || steps == pattern_.steps) return;
  if (!orig_steps_) { original_ = pattern_; orig_steps_ = pattern_.steps; }     // Zurueckziehen bringt alles wieder
  Resize(&pattern_, original_, steps, options_);
  dirty_ = true;
  want_beats_ = pattern_.steps / 4.0;
  len_tries_ = 0;
  SendLength();
  Refresh();
}
void Document::PreviewSteps(int steps) {
  if (loading_ || where() != Where::kReady) return;
  if (preview_ && shown_.steps == steps) return;
  shown_ = pattern_;
  Resize(&shown_, orig_steps_ ? original_ : pattern_, steps, options_);
  shown_result_ = Run(shown_, options_);
  preview_ = true;
  Touch();
}
void Document::PreviewRule(int pad, const Rule& r) {
  if (loading_ || where() != Where::kReady) return;
  shown_ = pattern_;
  for (auto& x : shown_.rules[pad]) if (x.id == r.id) x = r;
  shown_result_ = Run(shown_, options_);
  preview_ = true;
  Touch();
}
int Document::AddRule(int pad, Rule r) {
  if (loading_ || where() != Where::kReady || pattern_.rules[pad].size() >= static_cast<size_t>(kMaxRules)) return 0;
  r.id = next_id_++;
  pattern_.rules[pad].push_back(r);
  Changed();
  return r.id;
}
void Document::OrderRule(int pad, int id, int to) {
  if (loading_) return;
  auto& l = pattern_.rules[pad];
  const auto it = std::find_if(l.begin(), l.end(), [id](const Rule& r) { return r.id == id; });
  to = std::min(static_cast<int>(l.size()) - 1, std::max(0, to));
  if (it == l.end() || it - l.begin() == to) return;
  const Rule r = *it;
  l.erase(it);
  l.insert(l.begin() + to, r);
  Changed();
}
double Document::PlayPosition(double now) const {
  if (playing_ < 0) return -1;
  const double n = std::max(1, pattern_.steps), p = std::fmod(phase_ + std::min(2.0, (now - phase_at_) * bpm_ / 15000), n);
  return p < 0 ? p + n : p;
}
void Document::ChangeRule(int pad, const Rule& r) { if (loading_) return; for (auto& x : pattern_.rules[pad]) if (x.id == r.id) x = r; Changed(); }
void Document::RemoveRule(int pad, int id) {
  if (loading_) return;
  auto& l = pattern_.rules[pad];
  l.erase(std::remove_if(l.begin(), l.end(), [id](const Rule& r) { return r.id == id; }), l.end());
  Changed();
}
void Document::ApplyRule(int pad, int id) { if (loading_) return; Apply(&pattern_, pad, id, options_); Changed(); }
void Document::Undo() {
  if (loading_ || undo_.empty() || where() != Where::kReady) return;
  const int steps = pattern_.steps;
  pattern_ = undo_.back();
  undo_.pop_back();
  if (pattern_.steps != steps) { want_beats_ = pattern_.steps / 4.0; len_tries_ = 0; SendLength(); }
  Changed();
}
void Document::CreateClip() {
  if (where() != Where::kNoClip) return;
  out_.push_back("A " + std::to_string(std::max(1, BarSteps() * 2 / 4)));
}

// --- Speichern im Bitwig-Projekt: lesbarer Text ---------------------------------------------

std::string Document::Save() const {
  std::string s = "rules 1\n";
  for (auto& o : settings_) s += "set " + o.first + " " + std::to_string(o.second) + "\n";
  std::map<int, Pattern> all = clips_;
  if (clip_ && !foreign_ && !loading_) all[scene_] = pattern_;
  for (auto& c : all) s += "clip " + std::to_string(c.first) + " " + std::to_string(c.second.steps) + "\n" + Write(c.second);
  return s + "end\n";
}

bool Document::Load(const std::string& text) {
  std::istringstream in(text);
  std::string line;
  if (!std::getline(in, line) || line != "rules 1") return false;
  std::map<int, Pattern> clips;
  std::map<std::string, int> settings;
  Pattern* now = nullptr;
  bool complete = false;
  while (std::getline(in, line)) {
    std::istringstream w(line);
    std::string kind;
    w >> kind;
    if (kind == "end") { complete = true; break; }
    if (kind == "set") { std::string k; int v; if (w >> k >> v) settings[k] = v; continue; }
    if (kind == "clip") {
      int scene, steps;
      if (!(w >> scene >> steps)) return false;
      now = &clips[scene];
      now->steps = std::min(kMaxSteps, std::max(2, steps));
      continue;
    }
    if (now) ReadLine(now, line);
  }
  if (!complete) return false;
  clips_.swap(clips);
  for (auto& s : settings) if (!settings_.count(s.first)) settings_[s.first] = s.second;
  undo_.clear();
  dirty_ = false;
  if (clip_ && !loading_) { const bool f = foreign_; if (!f) Snapshot(now_); }
  Touch();
  return true;
}

}  // namespace rules
