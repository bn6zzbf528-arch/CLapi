#include "ui/surface.h"

#include <algorithm>
#include <cmath>

namespace rules {
namespace {

const Color kWhite{1, 1, 1, 1}, kHoney{1, 211 / 255.0, 125 / 255.0, 1};
const char* const kBin = "Dump";
constexpr int kNewNote = 89;

// --- Anordnung -----------------------------------------------------------------------------
const Rect kLengthField{76, 8, 74, 18}, kUndoField{598, 8, 62, 18}, kPattern{20, 34, 640, 292}, kInfo{20, 692, 640, 32};
constexpr double kX0 = 32, kY0 = 44, kNames_ = 92, kGridX = kX0 + kNames_, kGridW = 616 - kNames_, kLanesH = 272;
constexpr double kRowsY = 340, kRowH = 56, kPitch = 61, kGuestsY = kRowsY + kMaxRules * kPitch;
constexpr double kRowX = 20, kRowW = 640;
const Rect kGuestRow{kRowX, kGuestsY, kRowW, 36};
// Lage innerhalb einer Regelzeile, von ihrer linken oberen Ecke aus
const Rect kGripBox{0, 0, 26, kRowH}, kModeBox{26, 19, 54, 18}, kEveryBox{86, 4, 95, 48}, kStartBox{185, 4, 95, 48};
const Rect kMuteBox{290, 3, 66, 14}, kVelocityBox{290, 21, 66, 14}, kRelativeBox{290, 39, 66, 14}, kAmountBox{362, 4, 48, 48};
const Rect kTargetBox{415, 14, 141, 28}, kTargetField{457, 16, 98, 24}, kBypassBox{568, 8, 60, 16}, kApplyBox{568, 32, 60, 16};
constexpr double kKnob = 22;
const Rect kGuestButtons[4] = {{391, 10, 55, 16}, {453, 10, 52, 16}, {512, 10, 60, 16}, {579, 10, 49, 16}};

Rect At(const Rect& r, double x, double y) { return {r.x + x, r.y + y, r.w, r.h}; }
Color Mix(const Color& a, const Color& b, double t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }
std::string Signed(int v) { return v > 0 ? "+" + std::to_string(v) : v < 0 ? "\xe2\x88\x92" + std::to_string(-v) : "0"; }
std::string Ordinal(int n) { return std::to_string(n) + (n == 2 ? "nd" : n == 3 ? "rd" : "th"); }
std::string Count(int n, const char* what) { return std::to_string(n) + " " + what + (n == 1 ? "" : "s"); }
std::string Big(std::string s) { if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 32); return s; }
double Letters(const std::string& s) { double n = 0; for (unsigned char c : s) n += (c & 0xC0) != 0x80; return n; }

// Zeichnet alles mit gemeinsamer Deckkraft: fuer Zeilen, die kommen und gehen.
class Veil : public Canvas {
 public:
  Veil(Canvas& g, double a) : g_(g), a_(a) {}
  void Fill(const Rect& r, double k, const Color& c) override { g_.Fill(r, k, c.Alpha(a_)); }
  void Gradient(const Rect& r, double k, const Color& a, const Color& b, double t) override { g_.Gradient(r, k, a.Alpha(a_), b.Alpha(a_), t); }
  void FadeBand(const Rect& r, double f, const Color& c) override { g_.FadeBand(r, f, c.Alpha(a_)); }
  void Stroke(const Rect& r, double k, double w, const Color& c) override { g_.Stroke(r, k, w, c.Alpha(a_)); }
  void Line(double a, double b, double c, double d, double w, const Color& k) override { g_.Line(a, b, c, d, w, k.Alpha(a_)); }
  void Circle(double x, double y, double r, const Color& c) override { g_.Circle(x, y, r, c.Alpha(a_)); }
  void Arc(double x, double y, double r, double a, double b, double w, const Color& c) override { g_.Arc(x, y, r, a, b, w, c.Alpha(a_)); }
  void Text(double x, double y, const std::string& s, double z, double p, const Color& c, Align a) override { g_.Text(x, y, s, z, p, c.Alpha(a_), a); }
 private:
  Canvas& g_;
  double a_;
};

}  // namespace

Color Hsl(double h, double s, double l) {
  auto f = [&](double n) {
    const double k = std::fmod(n + h / 30, 12), a = s * std::min(l, 1 - l);
    return l - a * std::max(-1.0, std::min({k - 3, 9 - k, 1.0}));
  };
  return {f(0), f(8), f(4), 1};
}

// --- Bausteine -----------------------------------------------------------------------------

// lit: 0 ruhig, 1 heller (Maus darueber), 2 honiggelb (APPLY wuerde es festschreiben)
void Surface::Panel(Canvas& g, const Rect& r, double radius, bool dark, int lit, bool fill) {
  const double level = doc_->Look(dark ? "darkLevel" : "lightLevel", dark ? 28 : 41), hue = doc_->Look(dark ? "darkHue" : "lightHue", 211);
  const double spread = doc_->Look("gradient", 15) * (dark ? .6 : 1) / 2;
  if (fill) g.Gradient(r, radius, Hsl(hue, .64, (level + spread) / 100), Hsl(hue, .66, std::max(3.0, level - spread) / 100), 90 + doc_->Look("angle", 40));
  if (lit < 0) return;
  const double base = doc_->Look("lineOpacity", 23) / 100.0, op = lit == 2 ? std::min(.97, std::max(.75, base * 2)) : std::min(.97, lit ? std::max(base * 1.9, .3) : base);
  const Color c = lit == 2 ? kHoney : kWhite;
  const int w = std::max(1, doc_->Look("lineWidth", 2));
  for (int i = 0; i < w; ++i) g.Stroke({r.x - i - .5, r.y - i - .5, r.w + 2 * i + 1, r.h + 2 * i + 1}, radius + i + .5, 1, c.Alpha(op * (1 - static_cast<double>(i) / w)));
}

void Surface::Button(Canvas& g, const Rect& r, const std::string& text, bool on, bool off, bool lit) {
  Veil v(g, off ? .4 : 1);
  Panel(v, r, std::min<double>(doc_->Look("corners", 8), 4), true, lit && !off);
  v.Text(r.x + r.w / 2, r.y + r.h / 2 + 3.3, text, 9, .6, on ? kHoney : kWhite, Canvas::kCenter);
}

// kind 0 EVERY, 1 START, 2 Velocity
void Surface::Knob(Canvas& out, double x, double y, int kind, const Rule& r, bool off, bool lit) {
  Veil g(out, off ? .35 : 1);
  Panel(g, {x - kKnob, y - kKnob, 2 * kKnob, 2 * kKnob}, kKnob, true, lit && !off);
  std::string text;
  if (kind < 2) {
    const bool many = r.every > 10;
    for (int i = 0; i < r.every; ++i) {
      const double a = (-90 + i * 360.0 / r.every) * M_PI / 180;
      const bool here = kind == 1 && i == (r.start - 1) % r.every;
      g.Circle(x + 16.4 * std::cos(a), y + 16.4 * std::sin(a), kind == 0 ? (many ? 2.6 : 3.1) : here ? (many ? 3.4 : 4.2) : (many ? 1.9 : 2.4), kHoney);
    }
    text = std::to_string(kind ? r.start : r.every);
  } else {
    g.Arc(x, y, 16.5, -225, 45, 2.6, kWhite.Alpha(.26));
    g.Arc(x, y, 16.5, -96, -84, 2.6, kWhite.Alpha(.62));
    const double end = -90 + 1.35 * r.amount;
    if (r.amount > 5) g.Arc(x, y, 16.5, -83, end, 3, kHoney);
    if (r.amount < -5) g.Arc(x, y, 16.5, end, -97, 3, kHoney);
    text = Signed(r.amount) + (r.relative && r.amount ? "%" : "");
  }
  g.Text(x, y + (kind == 2 ? 3.9 : 4.4), text, kind == 2 ? (text.size() > 5 ? 9.5 : 11) : 12.5, 0, kWhite, Canvas::kCenter);
}

// --- Was die Leiste sagt ---------------------------------------------------------------------

std::string Surface::Label(int pad) const {
  const Pad& p = doc_->pads()[pad];
  return p.exists && !p.label.empty() ? p.label : "Pad " + std::to_string(pad + 1);
}
std::string Surface::Name(int pad) const {
  const Pad& p = doc_->pads()[pad];
  return p.exists && !p.name.empty() ? p.name : "Pad " + std::to_string(pad + 1) + (p.exists ? "" : " (empty)");
}
std::string Surface::What(const Rule& r, int pad) const {
  if (r.off) return "Rule is bypassed";
  const std::string who = "every " + (r.every == 1 ? "" : Ordinal(r.every) + " ") + (r.steps ? "step" : "note") + " of " + Label(pad);
  if (r.act == Rule::Act::kMute) return "Mutes " + who;
  const bool moves = r.target >= 0 && r.target != pad;
  const std::string how = r.amount < 0 ? "softens" : r.amount > 0 ? "accents" : "";
  if (how.empty() && !moves) return "Picks " + who + ", nothing changed yet";
  return Big(how.empty() ? "moves" : moves ? how + " and moves" : how) + " " + who + (moves ? " to " + Label(r.target) : "");
}

std::string Surface::Info() const {
  if (!hint_.empty()) return hint_;
  switch (doc_->where()) {
    case Document::Where::kOffline: return "Waiting for Bitwig: add the controller \xe2\x80\x9cRules\xe2\x80\x9d in the settings";
    case Document::Where::kOtherTrack: return "Select the track " + doc_->own_track() + " to work on its clips";
    case Document::Where::kNoDrums: return "Put a Drum Machine on this track";
    case Document::Where::kNoClip: return "Select an empty slot and click here to make a clip";
    default: break;
  }
  if (const Rule* r = Find(hover_.rule)) { if (hover_.zone >= kRow && hover_.zone < kGuest) return What(*r, lane_); }
  int own = 0, guests = 0, shared = 0;
  for (const Cell& c : doc_->result().lane[lane_]) { own += c.own.vel > 0; guests += static_cast<int>(c.guests.size()); shared += c.heard >= 0 && c.own.vel; }
  std::string s = Name(lane_) + " \xc2\xb7 " + (own ? Count(own, "note") : "no notes");
  if (guests) s += ", " + Count(guests, "guest");
  if (shared) s += ", " + std::to_string(shared) + " sharing a seat";
  return s;
}

// --- Regeln und Gaeste -------------------------------------------------------------------------

const Rule* Surface::Find(int id, int* pad) const {
  if (!id) return nullptr;
  for (int l = 0; l < kPads; ++l) for (const Rule& r : doc_->pattern().rules[l]) if (r.id == id) { if (pad) *pad = l; return &r; }
  return nullptr;
}
std::vector<Surface::GuestRef> Surface::Guests() const {
  std::vector<GuestRef> v;
  if (doc_->where() != Document::Where::kReady) return v;
  for (int l = kPads - 1; l >= 0; --l) for (const Rule& r : doc_->pattern().rules[l]) if (l != lane_ && r.target == lane_ && r.act != Rule::Act::kMute) v.push_back({l, r});
  return v;
}
std::vector<Surface::Chip> Surface::Chips(bool* more) const {
  std::vector<Chip> v;
  const auto g = Guests();
  *more = false;
  double x = 124;
  for (size_t i = 0; i < g.size(); ++i) {
    const GuestRef& r = g[(i + static_cast<size_t>(first_guest_)) % g.size()];
    const double w = Letters(Label(r.pad)) * 7.4 + 16;
    if (x + w > 370) { *more = true; break; }
    v.push_back({{x, 0, w, kGuestRow.h}, r.rule.id});
    x += w;
  }
  return v;
}
int Surface::Highlight() const {
  if (held_.zone >= kRow && held_.zone < kGuest) return held_.zone == kGrip ? 0 : held_.rule;
  if (hover_.zone >= kRow && hover_.zone < kGuest) return hover_.rule;
  if (hover_.zone >= kGuest && hover_.zone != kMoreGuests) return hover_.rule;
  return 0;
}
bool Surface::Baking(int rule) const {
  if (hover_.zone != kApply && hover_.zone != kGuestApply) return false;
  int a = -1, b = -1;
  const Rule* r = Find(rule, &a);
  const Rule* up_to = Find(hover_.rule, &b);
  if (!r || !up_to || a != b || r->off || up_to->off) return false;
  return r->id == up_to->id || (doc_->options().apply == 0 && r < up_to);
}

void Surface::Lanes() {
  const int show = doc_->Look("show", 0);
  if ((held_.zone != kNothing && !lanes_.empty()) || (hover_.zone >= kNames && hover_.zone <= kGrid && !lanes_.empty() && show == 2)) return;   // nichts unter der Hand wegziehen
  std::vector<int> v;
  for (int pad = kPads - 1; pad >= 0; --pad) {
    bool there = show == 0 || pad == lane_;
    if (show >= 1 && show < 2) there = there || doc_->pads()[pad].exists;
    if (!there && !doc_->pattern().rules[pad].empty()) there = true;
    if (!there) for (const Cell& c : doc_->result().lane[pad]) if (c.own.vel || c.ghost || !c.guests.empty()) { there = true; break; }
    if (there) v.push_back(pad);
  }
  if (v != lanes_) { lanes_.swap(v); Touch(); }
}
int Surface::LaneRow(int pad) const {
  for (size_t i = 0; i < lanes_.size(); ++i) if (lanes_[i] == pad) return static_cast<int>(i);
  return -1;
}

void Surface::Sync(bool still) {
  const bool ready = doc_->where() == Document::Where::kReady;
  if (rows_lane_ != lane_ || !ready) { rows_.clear(); rows_lane_ = ready ? lane_ : -1; still = true; }
  if (!ready) return;
  const auto& rules = doc_->pattern().rules[lane_];
  for (RowView& v : rows_) v.leaving = std::none_of(rules.begin(), rules.end(), [&](const Rule& r) { return r.id == v.rule.id; });
  for (size_t i = 0; i < rules.size(); ++i) {
    auto it = std::find_if(rows_.begin(), rows_.end(), [&](const RowView& v) { return v.rule.id == rules[i].id; });
    if (it == rows_.end()) { RowView v; v.y = static_cast<double>(i) * kPitch; v.alpha = still ? 1 : 0; rows_.push_back(v); it = rows_.end() - 1; }
    it->rule = rules[i];
    it->of = static_cast<int>(i);
    if (still) { it->y = static_cast<double>(i) * kPitch; it->alpha = 1; it->x = 0; }
  }
}

void Surface::Animate(double now) {
  const double dt = std::min(100.0, std::max(0.0, now - last_ms_));
  last_ms_ = now;
  if (seen_ != doc_->revision()) { seen_ = doc_->revision(); Sync(false); Lanes(); }
  bool moving = false;
  const double k = 1 - std::exp(-dt / 65);
  for (RowView& v : rows_) {
    const bool mine = held_.zone == kGrip && held_.rule == v.rule.id;
    const double y = v.of * kPitch, a = v.leaving ? 0 : mine && out_ ? .35 : 1;
    if (!mine && !v.leaving) {
      if (std::fabs(v.y - y) > .3) { v.y += (y - v.y) * k; moving = true; } else if (v.y != y) { v.y = y; moving = true; }
      if (std::fabs(v.x) > .3) { v.x -= v.x * k; moving = true; } else if (v.x != 0) { v.x = 0; moving = true; }
    }
    if (std::fabs(v.alpha - a) > .01) { v.alpha += (a - v.alpha) * (v.leaving ? 1 - std::exp(-dt / 130) : k); moving = true; } else v.alpha = a;
  }
  const size_t n = rows_.size();
  rows_.erase(std::remove_if(rows_.begin(), rows_.end(), [](const RowView& v) { return v.leaving && v.alpha < .02; }), rows_.end());
  if (cool_ > 0) { cool_ = std::max(0.0, cool_ - dt / 450); if (cool_ == 0) { cooling_.clear(); fading_.clear(); fading_vel_.clear(); } moving = true; }
  if (moving || n != rows_.size()) Touch();
}

int Surface::Playhead(double now, Rect out[2], double* opacity) const {
  *opacity = doc_->Look("playheadOpacity", 20) / 100.0;
  if (doc_->where() != Document::Where::kReady) return 0;
  const double p = doc_->PlayPosition(now - doc_->Look("playheadShift", 0));
  if (p < 0) return 0;
  const int n = doc_->pattern().steps;
  if (p >= n) return 0;                           // die Laenge wird gerade kuerzer gezogen
  const double w = kGridW / n, h = lanes_.empty() ? kLanesH : std::min<double>(kLanesH, std::min(24.0, kLanesH / static_cast<double>(lanes_.size())) * static_cast<double>(lanes_.size()));
  if (doc_->Look("playhead", 0) == 1) { *opacity = std::min(1.0, *opacity * 4); out[0] = {kGridX + p * w - .75, kY0, 1.5, h}; return 1; }
  const double x = kGridX + p * w, end = kGridX + kGridW;
  out[0] = {x, kY0, std::min(w, end - x), h};
  if (x + w <= end) return 1;
  out[1] = {kGridX, kY0, x + w - end, h};
  return 2;
}

// --- Zeichnen ----------------------------------------------------------------------------------

void Surface::Paint(Canvas& g) {
  if (lanes_.empty()) Lanes();
  if (rows_lane_ != lane_) Sync(true);
  const double radius = doc_->Look("corners", 8);
  const bool ready = doc_->where() == Document::Where::kReady;
  Panel(g, {0, 0, kWidth, kHeight}, 0, false, -1);

  g.Text(20, 21, "Length", 11, 1, kWhite, Canvas::kLeft);
  Panel(g, kLengthField, std::min(radius, 6.0), true, hover_.zone == kLength || held_.zone == kLength);
  g.Text(kLengthField.x + kLengthField.w / 2, 21, ready ? doc_->LengthText() : "\xe2\x80\x93", 11, 1, kWhite, Canvas::kCenter);
  g.Text(164, 21, "Meter " + std::to_string(doc_->meter_num()) + "/" + std::to_string(doc_->meter_den()), 11, 1, kWhite.Alpha(.75), Canvas::kLeft);
  {
    Veil v(g, doc_->CanUndo() ? 1 : .4);
    Panel(v, kUndoField, std::min(radius, 6.0), true, hover_.zone == kUndo && doc_->CanUndo());
    v.Text(kUndoField.x + kUndoField.w / 2, 21, "Undo", 11, 1, kHoney, Canvas::kCenter);
  }
  PaintPattern(g);

  if (ready) {
    const size_t n = doc_->pattern().rules[lane_].size();
    if (n < static_cast<size_t>(kMaxRules)) {
      const Rect r{kRowX, kRowsY + static_cast<double>(n) * kPitch, kRowW, kRowH};
      const bool lit = hover_.zone == kAdd;
      g.Stroke({r.x - .5, r.y - .5, r.w + 1, r.h + 1}, radius + .5, 1, kWhite.Alpha(lit ? .35 : .1));
      g.Text(r.x + 26, r.y + 31.5, "+ Rule", 10, .7, kWhite.Alpha(lit ? 1 : .55), Canvas::kLeft);
    }
    for (const RowView& v : rows_) if (!(held_.zone == kGrip && held_.rule == v.rule.id)) PaintRow(g, v);
    PaintGuests(g);
    for (const RowView& v : rows_) if (held_.zone == kGrip && held_.rule == v.rule.id) PaintRow(g, v);
  }
  Panel(g, kInfo, radius, true, 0);
  g.Text(kInfo.x + 12, kInfo.y + 20, Info(), 11, 1, kWhite, Canvas::kLeft);
}

void Surface::PaintPattern(Canvas& g) {
  const bool ready = doc_->where() == Document::Where::kReady;
  Panel(g, kPattern, doc_->Look("corners", 8), true, 0);
  const Pattern& p = doc_->pattern();
  const Result& res = doc_->result();
  const int n = ready ? p.steps : 32, bar = doc_->BarSteps(), beat = doc_->meter_den() == 8 ? (doc_->meter_num() % 3 ? 2 : 6) : 4, rows = static_cast<int>(lanes_.size());
  const double w = kGridW / n, gap = std::min(5.0, w * .3), high = std::min(24.0, kLanesH / rows), bottom = kY0 + high * rows;
  const double fade = doc_->Look("laneFade", 1), h = std::floor(high * .72);
  const int sel = LaneRow(lane_);
  if (sel >= 0) g.FadeBand({kPattern.x, kY0 + sel * high - fade, kPattern.w, high + 2 * fade}, 2 * fade, kWhite.Alpha(doc_->Look("laneOpacity", 25) / 100.0));
  for (int i = 0; i <= n; ++i) {
    const bool strong = i % bar == 0 || i == n;
    if (strong || (i % bar % beat == 0 && beat * w > 9)) g.Line(kGridX + i * w, kY0, kGridX + i * w, bottom, 1, kWhite.Alpha(strong ? .38 : .16));
  }
  if (rows == kPads) for (int r = 4; r < kPads; r += 4) g.Line(kPattern.x, kY0 + r * high, kPattern.x + kPattern.w, kY0 + r * high, 1, kWhite.Alpha(.08));

  // Wessen Noten sollen auffallen, und in welchen Lanes tritt der Rest zurueck?
  int home = -1;
  const int hot = Highlight();
  const Rule* rule = Find(hot, &home);
  const bool guest_view = hover_.zone >= kGuest, active = rule && !rule->off;
  const int target = active && rule->act != Rule::Act::kMute && rule->target != home ? rule->target : -1;

  for (int row = 0; row < rows; ++row) {
    const int pad = lanes_[row];
    const double y = std::round(kY0 + row * high + (high - h) / 2);
    const Pad& info = doc_->pads()[pad];
    if (held_.zone == kTarget && target == pad) g.Fill({kPattern.x, kY0 + row * high, kPattern.w, high}, 0, kHoney.Alpha(.16));
    g.Text(kX0 + 2, y + h / 2 + 3.7, info.exists ? Label(pad) : "\xe2\x80\x93", 10, .7, kWhite.Alpha(info.exists ? 1 : .4), Canvas::kLeft);
    if (!ready) continue;
    if (!p.rules[pad].empty()) {
      const bool asleep = std::all_of(p.rules[pad].begin(), p.rules[pad].end(), [](const Rule& r) { return r.off; });
      g.Circle(kX0 - 5.5, y + h / 2, guest_view && pad == home ? 3 : 2, kHoney.Alpha(asleep ? .4 : 1));
    }
    const bool dim = active && (guest_view || pad == home || pad == target);
    for (int i = 0; i < n; ++i) {
      const Cell& c = res.lane[pad][i];
      const double x = kGridX + i * w + gap / 2, bw = w - gap, round = std::min(1.5, w * .2);
      auto box = [&](int vel) { const double t = std::max(1.0, h * vel / 127); return Rect{x, y + h - t, bw, t}; };
      const bool mine = std::find(c.touched.begin(), c.touched.end(), hot) != c.touched.end();
      const bool guest = c.heard >= 0;
      const bool from_hot = guest && c.guests[c.heard].rule == hot;
      if (c.out.vel) {
        Color k = guest ? kHoney : kWhite;
        if (cool_ > 0 && !guest && std::find(cooling_.begin(), cooling_.end(), std::make_pair(pad, i)) != cooling_.end()) k = Mix(kWhite, kHoney, cool_);
        g.Fill(box(c.out.vel), round, k.Alpha(dim && !(guest ? from_hot : mine) ? .22 : 1));
      } else if (c.ghost) {
        g.Stroke(box(c.ghost), round, 1, kWhite.Alpha(dim ? (mine ? 1 : .15) : pad == lane_ ? .6 : .35));
      }
      if (c.own.vel && !c.guests.empty() && c.out.vel) {     // einer sitzt darunter: ganz leiser Strich in seiner Farbe
        const bool quiet_only = !guest && std::all_of(c.guests.begin(), c.guests.end(), [&](const Guest& q) { const Rule* r = Find(q.rule); return r && r->mute; });
        if (!quiet_only) g.Fill({x + .6, y + h - 1, std::max(.5, bw - 1.2), 1}, 0, (guest ? kWhite : kHoney).Alpha(dim ? .22 : 1));
      }
      if (dim && !from_hot) for (const Guest& q : c.guests) if (q.rule == hot) {   // stummer Gast der Regel
        g.Fill(box(q.vel), round, kHoney.Alpha(.4));
        g.Stroke(box(q.vel), round, 1, kHoney);
      }
    }
    if (cool_ > 0) for (size_t k = 0; k < fading_.size(); ++k) if (fading_[k].first == pad && fading_[k].second < n && !res.lane[pad][fading_[k].second].out.vel) {
      const double t = std::max(1.0, h * fading_vel_[k] / 127);
      g.Stroke({kGridX + fading_[k].second * w + gap / 2, y + h - t, w - gap, t}, std::min(1.5, w * .2), 1, kWhite.Alpha(.6 * cool_));
    }
  }
}

void Surface::PaintRow(Canvas& out, const RowView& v) {
  if (v.alpha <= 0) return;
  Veil g(out, v.alpha);
  const Rule& r = v.rule;
  const double x = kRowX + v.x, y = kRowsY + v.y, radius = doc_->Look("corners", 8);
  const bool held = held_.zone == kGrip && held_.rule == r.id, over = (hover_.rule == r.id && hover_.zone >= kRow && hover_.zone < kGuest) || held_.rule == r.id;
  auto at = [&](Zone z) { return (held_.zone == kNothing ? hover_ : held_).zone == z && (held_.zone == kNothing ? hover_ : held_).rule == r.id; };
  Panel(g, {x, y, kRowW, kRowH}, radius, false, Baking(r.id) ? 2 : over ? 1 : 0, held);
  for (int i = 0; i < 6; ++i) g.Circle(x + 10.5 + i % 2 * 5, y + 23 + i / 2 * 5, 1.1, kWhite.Alpha(held ? .9 : over ? .65 : .3));

  Veil k(g, r.off ? .4 : 1);
  const bool mute = r.act == Rule::Act::kMute;
  Button(k, rules::At(kModeBox, x, y), r.steps ? "Steps" : "Notes", false, false, at(kMode));
  k.Text(x + 88, y + 31.5, "Every", 10, .7, kWhite, Canvas::kLeft);
  Knob(k, x + 157, y + 28, 0, r, false, at(kEvery));
  k.Text(x + 187, y + 31.5, "Start", 10, .7, kWhite, Canvas::kLeft);
  Knob(k, x + 256, y + 28, 1, r, false, at(kStart));
  Button(k, rules::At(kMuteBox, x, y), "Mute", mute, false, at(kMute));
  Button(k, rules::At(kVelocityBox, x, y), "Velocity", !mute, false, at(kVelocity));
  Button(k, rules::At(kRelativeBox, x, y), r.relative ? "Relative" : "Absolute", false, mute, at(kRelative));
  Knob(k, x + 386, y + 28, 2, r, mute, at(kAmount));
  {
    Veil m(k, mute ? .35 : 1);
    const bool stays = r.target < 0 || r.target == lane_;   // beim Ziehen ist das schon die Vorschau
    m.Text(x + 417, y + 31.5, "Move", 10, .7, kWhite, Canvas::kLeft);
    Panel(m, rules::At(kTargetField, x, y), std::min(radius, 6.0), true, at(kTarget) && !mute);
    m.Text(x + kTargetField.x + kTargetField.w / 2, y + 31.5, stays ? "\xe2\x88\x92" : Label(r.target), 10, .7, stays ? kWhite : kHoney, Canvas::kCenter);
  }
  Button(g, rules::At(kBypassBox, x, y), "Bypass", r.off, false, at(kBypass));
  Button(g, rules::At(kApplyBox, x, y), r.off ? kBin : "Apply", false, false, at(kApply));
}

void Surface::PaintGuests(Canvas& g) {
  const auto guests = Guests();
  if (guests.empty()) return;
  if (std::none_of(guests.begin(), guests.end(), [&](const GuestRef& r) { return r.rule.id == guest_; })) guest_ = guests[0].rule.id;
  const bool over = hover_.zone >= kGuest;
  Panel(g, kGuestRow, doc_->Look("corners", 8), false, hover_.zone == kGuestApply ? 2 : over ? 1 : 0, false);
  g.Text(kGuestRow.x + 26, kGuestRow.y + 21.5, "Guests from", 10, .7, kWhite, Canvas::kLeft);
  bool more = false;
  for (const Chip& c : Chips(&more)) {
    int pad = 0;
    const Rule* r = Find(c.rule, &pad);
    if (!r) continue;
    const bool on = c.rule == guest_, asleep = r->off || r->mute;
    const Color k = (on ? kHoney : kWhite).Alpha((on || (hover_.zone == kGuest && hover_.rule == c.rule) ? 1 : .6) * (asleep ? .6 : 1));
    const double x = kGuestRow.x + c.box.x + c.box.w / 2;
    g.Text(x, kGuestRow.y + 21.5, Label(pad), 10, .7, k, Canvas::kCenter);
    if (asleep) g.Line(x - c.box.w / 2 + 8, kGuestRow.y + 18, x + c.box.w / 2 - 8, kGuestRow.y + 18, 1, k);
  }
  if (more) g.Text(kGuestRow.x + 380, kGuestRow.y + 21.5, "\xe2\x80\xa6", 12, 0, kWhite.Alpha(hover_.zone == kMoreGuests ? 1 : .6), Canvas::kCenter);
  const Rule* r = Find(guest_);
  if (!r) return;
  Button(g, rules::At(kGuestButtons[0], kGuestRow.x, kGuestRow.y), "Apply", false, r->off, hover_.zone == kGuestApply);
  Button(g, rules::At(kGuestButtons[1], kGuestRow.x, kGuestRow.y), "Mute", r->mute, r->off, hover_.zone == kGuestMute);
  Button(g, rules::At(kGuestButtons[2], kGuestRow.x, kGuestRow.y), "Bypass", r->off, false, hover_.zone == kGuestBypass);
  Button(g, rules::At(kGuestButtons[3], kGuestRow.x, kGuestRow.y), kBin, false, false, hover_.zone == kGuestDump);
}

// --- Bedienen ----------------------------------------------------------------------------------

Surface::Spot Surface::At(double x, double y) {
  Spot s;
  const bool ready = doc_->where() == Document::Where::kReady;
  if (ready && kLengthField.Has(x, y)) { s.zone = kLength; return s; }
  if (kUndoField.Has(x, y)) { s.zone = kUndo; return s; }
  if (kInfo.Has(x, y)) { s.zone = kBar; return s; }
  if (kPattern.Has(x, y) && !lanes_.empty()) {
    const int row = static_cast<int>(std::floor((y - kY0) / std::min(24.0, kLanesH / static_cast<double>(lanes_.size()))));
    if (row < 0 || row >= static_cast<int>(lanes_.size())) return s;
    s.pad = lanes_[row];
    const double t = (x - kGridX) / kGridW;
    if (t < 0) { s.zone = kNames; return s; }
    if (t >= 1 || !ready) return s;
    s.zone = kGrid;
    s.step = static_cast<int>(t * doc_->pattern().steps);
    return s;
  }
  if (!ready) return s;
  if (kGuestRow.Has(x, y) && !Guests().empty()) {
    s.rule = guest_;
    s.zone = kGuest;
    const double dx = x - kGuestRow.x, dy = y - kGuestRow.y;
    bool more = false;
    for (const Chip& c : Chips(&more)) if (c.box.Has(dx, dy)) { s.rule = c.rule; return s; }
    if (more && dx >= 368 && dx < 390) { s.zone = kMoreGuests; return s; }
    const Zone z[4] = {kGuestApply, kGuestMute, kGuestBypass, kGuestDump};
    for (int i = 0; i < 4; ++i) if (kGuestButtons[i].Has(dx, dy)) s.zone = z[i];
    return s;
  }
  const auto& rules = doc_->pattern().rules[lane_];
  for (size_t i = 0; i < rules.size(); ++i) {
    const Rect box{kRowX, kRowsY + static_cast<double>(i) * kPitch, kRowW, kRowH};
    if (!box.Has(x, y)) continue;
    const double dx = x - box.x, dy = y - box.y;
    s.rule = rules[i].id;
    s.zone = kRow;
    const std::pair<const Rect*, Zone> parts[] = {{&kGripBox, kGrip}, {&kModeBox, kMode}, {&kEveryBox, kEvery}, {&kStartBox, kStart}, {&kMuteBox, kMute}, {&kVelocityBox, kVelocity},
                                                  {&kRelativeBox, kRelative}, {&kAmountBox, kAmount}, {&kTargetBox, kTarget}, {&kBypassBox, kBypass}, {&kApplyBox, kApply}};
    for (auto& p : parts) if (p.first->Has(dx, dy)) s.zone = p.second;
    return s;
  }
  if (rules.size() < static_cast<size_t>(kMaxRules) && Rect{kRowX, kRowsY + static_cast<double>(rules.size()) * kPitch, kRowW, kRowH}.Has(x, y)) s.zone = kAdd;
  return s;
}

void Surface::Choose(int pad) {
  if (pad == lane_) return;
  lane_ = pad;
  guest_ = first_guest_ = 0;
  Sync(true);
}

void Surface::DoApply(int pad, int rule) {
  // Vorher merken, was gleich abkuehlt und was verblasst
  const Rule* last = Find(rule);
  if (!last || last->off) return;
  std::vector<int> ids;
  for (const Rule& r : doc_->pattern().rules[pad]) { if (!r.off && (doc_->options().apply == 0 || r.id == rule)) ids.push_back(r.id); if (r.id == rule) break; }
  auto in = [&](int id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); };
  cooling_.clear();
  fading_.clear();
  fading_vel_.clear();
  const Result& res = doc_->result();
  for (int l = 0; l < kPads; ++l) for (int i = 0; i < doc_->pattern().steps; ++i) {
    const Cell& c = res.lane[l][i];
    if (c.heard >= 0 && in(c.guests[c.heard].rule)) cooling_.push_back({l, i});
    if (l == pad && c.ghost && !c.touched.empty() && in(c.touched.back())) { fading_.push_back({l, i}); fading_vel_.push_back(c.ghost); }
  }
  cool_ = 1;
  doc_->BeginEdit();
  doc_->ApplyRule(pad, rule);
  doc_->EndEdit();
}

void Surface::Down(double x, double y, int clicks) {
  const Spot s = At(x, y);
  held_ = hover_ = s;
  down_x_ = x;
  down_y_ = y;
  out_ = false;
  way_ = 0;
  int pad = lane_;
  const Rule* found = Find(s.rule, &pad);
  Rule r = found ? *found : Rule();
  grabbed_ = r;
  auto change = [&](const Rule& n) { doc_->BeginEdit(); doc_->ChangeRule(pad, n); doc_->EndEdit(); };
  auto dump = [&] { doc_->BeginEdit(); doc_->RemoveRule(pad, s.rule); doc_->EndEdit(); hover_ = Spot(); };
  switch (s.zone) {
    case kBar: if (doc_->where() == Document::Where::kNoClip) doc_->CreateClip(); break;
    case kNames: Choose(s.pad); break;
    case kUndo: doc_->Undo(); break;
    case kLength:
      doc_->BeginEdit();
      start_ = doc_->pattern().steps;
      if (clicks == 2) { start_ = doc_->BarSteps(); doc_->PreviewSteps(start_); }
      break;
    case kGrid:
      Choose(s.pad);
      doc_->BeginEdit();
      step_ = last_ = s.step;
      was_ = doc_->pattern().base[s.pad][s.step].vel;
      if (!was_) doc_->SetNote(s.pad, step_, kNewNote);
      break;
    case kAdd: doc_->BeginEdit(); doc_->AddRule(lane_, Rule()); doc_->EndEdit(); break;
    case kMode: r.steps = !r.steps; change(r); break;
    case kMute: r.act = Rule::Act::kMute; change(r); break;
    case kVelocity: r.act = Rule::Act::kVelocity; change(r); break;
    case kRelative: if (r.act != Rule::Act::kMute) { r.relative = !r.relative; change(r); } break;
    case kBypass: case kGuestBypass: r.off = !r.off; change(r); break;
    case kGuestMute: if (!r.off) { r.mute = !r.mute; change(r); } break;
    case kApply: if (r.off) dump(); else { DoApply(pad, r.id); hover_ = Spot(); } break;
    case kGuestApply: if (!r.off) { DoApply(pad, r.id); hover_ = Spot(); } break;
    case kGuestDump: dump(); break;
    case kGuest: guest_ = s.rule; if (clicks == 2) Choose(pad); break;
    case kMoreGuests: { bool more; first_guest_ += std::max(1, static_cast<int>(Chips(&more).size())); first_guest_ %= std::max(1, static_cast<int>(Guests().size())); break; }
    case kGrip:
      doc_->BeginEdit();
      for (const RowView& v : rows_) if (v.rule.id == s.rule) grab_y_ = v.y;
      break;
    case kEvery: case kStart: case kAmount:
      doc_->BeginEdit();
      if (clicks == 2) {
        if (s.zone == kEvery) { r.every = 3; r.start = std::min(r.start, 3); }
        if (s.zone == kStart) r.start = 1;
        if (s.zone == kAmount) r.amount = 0;
        doc_->ChangeRule(pad, r);
        grabbed_ = r;
      }
      break;
    case kTarget:
      doc_->BeginEdit();
      if (clicks == 2 && r.act != Rule::Act::kMute) { r.target = -1; doc_->ChangeRule(pad, r); grabbed_ = r; }
      start_ = grabbed_.target < 0 ? lane_ : grabbed_.target;
      break;
    default: break;
  }
  Hint(s);
  Touch();
}

void Surface::Drag(double x, double y) {
  const double dx = x - down_x_, dy = down_y_ - y;
  auto detents = [&](double px) { return static_cast<int>(std::lround((dx + dy) / px)); };
  Rule r = grabbed_;
  switch (held_.zone) {
    case kLength: {
      const int most = std::min(kMaxSteps, doc_->BarSteps() * 8);
      doc_->PreviewSteps(std::min(most, std::max(2, start_ / 2 * 2 + 2 * detents(9))));
      break;
    }
    case kGrid:
      if (!way_ && std::max(std::fabs(dx), std::fabs(dy)) > 5) way_ = std::fabs(dy) > std::fabs(dx) ? 1 : 2;
      if (way_ == 1) {
        const int v = std::min(127, std::max(1, (was_ ? was_ : kNewNote) + static_cast<int>(std::lround(dy * 1.8))));
        doc_->SetNote(held_.pad, step_, v);
        hint_ = "Velocity " + std::to_string(v);
      } else if (way_ == 2) {
        const int n = doc_->pattern().steps, to = std::min(n - 1, std::max(0, static_cast<int>(std::floor((x - kGridX) / kGridW * n))));
        for (int i = last_;; i += to < last_ ? -1 : 1) {
          if (was_) doc_->SetNote(held_.pad, i, 0);
          else if (!doc_->pattern().base[held_.pad][i].vel) doc_->SetNote(held_.pad, i, kNewNote);
          if (i == to) break;
        }
        last_ = to;
      }
      break;
    case kEvery: r.every = std::min(16, std::max(1, r.every + detents(12))); r.start = std::min(r.start, r.every); break;
    case kStart: r.start = std::min(r.every, std::max(1, r.start + detents(12))); break;
    case kAmount: if (r.act != Rule::Act::kMute) r.amount = std::min(100, std::max(-100, r.amount + detents(1.3))); break;
    case kTarget: {
      if (r.act == Rule::Act::kMute) break;
      std::vector<int> to;                        // von unten nach oben
      for (int i = 0; i < kPads; ++i) if (i == lane_ || i == start_ || doc_->options().targets == 1 || doc_->pads()[i].exists) to.push_back(i);
      const int at = static_cast<int>(std::find(to.begin(), to.end(), start_) - to.begin());
      const int pad = to[static_cast<size_t>(std::min(static_cast<int>(to.size()) - 1, std::max(0, at + static_cast<int>(std::lround(dy / 14)))))];
      r.target = pad == lane_ ? -1 : pad;
      doc_->PreviewRule(lane_, r);                // man sieht sie wandern, klingen tun sie erst beim Loslassen
      hint_ = pad == lane_ ? "Notes stay here" : "Let go to drop the notes on " + Name(pad);
      break;
    }
    case kGrip: {
      const int n = static_cast<int>(doc_->pattern().rules[lane_].size());
      const double side = std::fabs(dx) < 24 ? 0 : dx - (dx > 0 ? 24 : -24), top = std::min((n - 1) * kPitch + 6, std::max(-6.0, grab_y_ - dy));
      out_ = std::fabs(side) > 70;
      if (!out_) doc_->OrderRule(lane_, held_.rule, static_cast<int>(std::lround(top / kPitch)));
      Sync(false);
      for (RowView& v : rows_) if (v.rule.id == held_.rule) { v.x = side; v.y = top; }
      hint_ = out_ ? "Let go to dump this rule" : "Order matters, each rule counts what is left";
      break;
    }
    default: break;
  }
  if (held_.zone == kEvery || held_.zone == kStart || held_.zone == kAmount) {
    const Rule* now = Find(held_.rule);
    if (now && (now->every != r.every || now->start != r.start || now->amount != r.amount)) doc_->ChangeRule(lane_, r);
    hint_.clear();
  }
  Touch();
}

void Surface::Up() {
  const Spot s = held_;
  if (s.zone == kGrid && was_ && !way_) doc_->SetNote(s.pad, step_, 0);
  if (s.zone == kLength) { const int n = doc_->pattern().steps; doc_->EndPreview(); doc_->SetSteps(n); }
  if (s.zone == kTarget) {
    const Rule* shown = Find(s.rule);
    Rule r = shown ? *shown : Rule();
    doc_->EndPreview();
    const Rule* now = Find(s.rule);
    if (shown && now && now->target != r.target) doc_->ChangeRule(lane_, r);
  }
  if (s.zone == kGrip && out_) doc_->RemoveRule(lane_, s.rule);
  if (s.zone == kGrid || s.zone == kLength || s.zone == kTarget || s.zone == kGrip || s.zone == kEvery || s.zone == kStart || s.zone == kAmount) doc_->EndEdit();
  held_ = Spot();
  out_ = false;
  hint_.clear();
  Touch();
}

void Surface::Hint(const Spot& s) {
  std::string t;
  int pad = lane_;
  const Rule* r = Find(s.rule, &pad);
  switch (s.zone) {
    case kLength: t = "Pull up or down in eighths, all counting restarts at the end"; break;
    case kUndo: t = "Takes back the last step"; break;
    case kGrid: t = "Click sets or removes a note, drag up or down for velocity"; break;
    case kNames: t = Name(s.pad); break;
    case kAdd: t = "Adds a rule that counts what is left"; break;
    case kGrip: t = "Drag to change the order, drag aside to dump the rule"; break;
    case kMode: t = r && r->steps ? "Counts steps, changes the notes it meets there" : "Counts the notes of this lane"; break;
    case kMute: t = "Takes the picked notes out"; break;
    case kVelocity: t = "Changes how loud the picked notes are"; break;
    case kRelative: t = r && r->relative ? "In percent of each note, loud ones change more" : "The same amount for every note"; break;
    case kTarget: t = "Pull up or down to pick a pad, let go to drop the notes there"; break;
    case kBypass: t = "Hear the pattern without this rule"; break;
    case kApply:
      if (r && r->off) t = "Throws this rule away";
      else if (r) {
        int above = 0;
        for (const Rule& x : doc_->pattern().rules[lane_]) { if (x.id == r->id) break; above += !x.off; }
        t = !above || doc_->options().apply == 1 ? "Makes this rule part of the pattern" : "Makes this rule and the " + (above > 1 ? std::to_string(above) : std::string("one")) + " above it part of the pattern";
      }
      break;
    case kGuest: if (r) t = What(*r, pad); break;
    case kMoreGuests: t = "Shows the other guests"; break;
    case kGuestApply: t = "Makes this rule part of the pattern, in both lanes"; break;
    case kGuestMute: t = "Keeps the guests quiet here, they do not go back"; break;
    case kGuestBypass: t = r && r->off ? "Lets the guests in again" : "Sends the guests back home"; break;
    case kGuestDump: t = "Throws this rule away, the guests go back home"; break;
    default: break;
  }
  hint_ = t;
}

void Surface::Move(double x, double y) {
  const Spot s = At(x, y);
  const std::string before = hint_;
  const bool same = s.zone == hover_.zone && s.rule == hover_.rule && (s.zone != kNames || s.pad == hover_.pad);
  hover_ = s;
  Hint(s);
  if (!same || before != hint_) { Lanes(); Touch(); }
}
void Surface::Leave() {
  hint_.clear();
  hover_ = Spot();
  Lanes();
  Touch();
}

Surface::Cursor Surface::cursor() const {
  switch (held_.zone != kNothing ? held_.zone : hover_.zone) {
    case kNothing: case kBar: case kRow: return Cursor::kArrow;
    case kLength: case kEvery: case kStart: case kAmount: case kTarget: return Cursor::kUpDown;
    case kGrip: return Cursor::kGrab;
    default: return Cursor::kHand;
  }
}

}  // namespace rules
