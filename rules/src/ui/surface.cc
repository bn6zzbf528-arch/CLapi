#include "ui/surface.h"

#include <algorithm>
#include <cmath>

namespace rules {
namespace {
const Color kWhite{1, 1, 1, 1}, kHoney{1, 211 / 255.0, 125 / 255.0, 1};
constexpr double kRow = 17, kNames_ = 92, kGridW = 616 - kNames_;
const Rect kLengthField{89, 16, 78, 22}, kUndoField{596, 18, 64, 18}, kPattern{20, 52, 640, 296}, kBar{20, 364, 640, 34};
constexpr double kX0 = 32, kY0 = 64;           // linke obere Ecke der Lanes
constexpr int kNewNote = 89;
}  // namespace

Color Hsl(double h, double s, double l) {
  auto f = [&](double n) {
    const double k = std::fmod(n + h / 30, 12), a = s * std::min(l, 1 - l);
    return l - a * std::max(-1.0, std::min({k - 3, 9 - k, 1.0}));
  };
  return {f(0), f(8), f(4), 1};
}

void Surface::Panel(Canvas& g, const Rect& r, double radius, bool dark, bool lit) {
  const double level = doc_->Look(dark ? "darkLevel" : "lightLevel", dark ? 28 : 41), hue = doc_->Look(dark ? "darkHue" : "lightHue", 211);
  const double spread = doc_->Look("gradient", 15) * (dark ? .6 : 1) / 2;
  g.Gradient(r, radius, Hsl(hue, .64, (level + spread) / 100), Hsl(hue, .66, std::max(3.0, level - spread) / 100), 90 + doc_->Look("angle", 40));
  if (!dark) return;
  const double op = std::min(.97, doc_->Look("lineOpacity", 23) / 100.0 * (lit ? 1.8 : 1));
  const int w = std::max(1, doc_->Look("lineWidth", 2));
  for (int i = 0; i < w; ++i) g.Stroke({r.x - i - .5, r.y - i - .5, r.w + 2 * i + 1, r.h + 2 * i + 1}, radius + i + .5, 1, kWhite.Alpha(op * (1 - static_cast<double>(i) / w)));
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
  int own = 0, guests = 0;
  for (const Cell& c : doc_->result().lane[lane_]) { own += c.out.vel && c.heard < 0; guests += c.heard >= 0; }
  const Pad& p = doc_->pads()[lane_];
  std::string s = p.exists && !p.name.empty() ? p.name : "Pad " + std::to_string(lane_ + 1) + " is empty";
  s += " \xc2\xb7 " + (own ? std::to_string(own) + (own == 1 ? " note" : " notes") : std::string("no notes"));
  if (guests) s += ", " + std::to_string(guests) + (guests == 1 ? " guest" : " guests");
  return s;
}

void Surface::Paint(Canvas& g) {
  const double radius = doc_->Look("corners", 8);
  const bool ready = doc_->where() == Document::Where::kReady;
  Panel(g, {0, 0, kWidth, kHeight}, 0, false, false);

  g.Text(20, 31, "Length", 11, 1, kWhite, Canvas::kLeft);
  Panel(g, kLengthField, std::min(radius, 11.0), true, hover_ == kLength || held_ == kLength);
  g.Text(kLengthField.x + kLengthField.w / 2, 31, ready ? doc_->LengthText() : "\xe2\x80\x93", 11, 1, kHoney, Canvas::kCenter);
  g.Text(186, 31, "Meter " + std::to_string(doc_->meter_num()) + "/" + std::to_string(doc_->meter_den()), 11, 1, kWhite.Alpha(.75), Canvas::kLeft);
  const double undo = doc_->CanUndo() ? 1 : .4;
  Panel(g, kUndoField, std::min(radius, 6.0), true, hover_ == kUndo && doc_->CanUndo());
  g.Text(kUndoField.x + kUndoField.w / 2, 30.6, "Undo", 10, .7, kWhite.Alpha(undo), Canvas::kCenter);

  Panel(g, kPattern, radius, true, false);
  const int n = ready ? doc_->pattern().steps : 32, bar = doc_->BarSteps(), beat = doc_->meter_den() == 8 ? (doc_->meter_num() % 3 ? 2 : 6) : 4;
  const double w = kGridW / n, gap = std::min(5.0, w * .3), gx = kX0 + kNames_, bottom = kY0 + kRow * kPads;
  const double fade = doc_->Look("laneFade", 1), row = kY0 + (kPads - 1 - lane_) * kRow;
  g.FadeBand({kPattern.x, row - fade, kPattern.w, kRow + 2 * fade}, 2 * fade, kWhite.Alpha(doc_->Look("laneOpacity", 25) / 100.0));
  for (int i = 0; i <= n; ++i) {
    const bool strong = i % bar == 0 || i == n;
    if (strong || (i % bar % beat == 0 && beat * w > 9)) g.Line(gx + i * w, kY0, gx + i * w, bottom, 1, kWhite.Alpha(strong ? .38 : .16));
  }
  for (int r = 4; r < kPads; r += 4) g.Line(kPattern.x, kY0 + r * kRow, kPattern.x + kPattern.w, kY0 + r * kRow, 1, kWhite.Alpha(.08));

  for (int pad = 0; pad < kPads; ++pad) {
    const double y = kY0 + (kPads - 1 - pad) * kRow + 3, h = 12;
    const Pad& p = doc_->pads()[pad];
    g.Text(kX0 + 2, y + 9.7, p.exists ? (p.label.empty() ? "Pad " + std::to_string(pad + 1) : p.label) : "\xe2\x80\x93", 10, .7, kWhite.Alpha(p.exists ? 1 : .4), Canvas::kLeft);
    if (!ready) continue;
    if (!doc_->pattern().rules[pad].empty()) g.Circle(kX0 - 5.5, y + 6, 2, kHoney);
    for (int i = 0; i < n; ++i) {
      const Cell& c = doc_->result().lane[pad][i];
      const double x = gx + i * w + gap / 2, bw = w - gap, round = std::min(1.5, w * .2);
      auto box = [&](int vel) { const double t = std::max(1.0, h * vel / 127); return Rect{x, y + h - t, bw, t}; };
      if (c.out.vel) g.Fill(box(c.out.vel), round, c.heard >= 0 ? kHoney : kWhite);
      else if (c.ghost) g.Stroke(box(c.ghost), round, 1, kWhite.Alpha(pad == lane_ ? .6 : .35));
      if (c.own.vel && !c.guests.empty()) g.Fill({x + .6, y + h - 1, bw - 1.2, 1}, 0, c.heard >= 0 ? kWhite : kHoney);
    }
  }
  if (ready && doc_->playing() >= 0 && doc_->playing() < n) g.Fill({gx + doc_->playing() * w, kY0, w, bottom - kY0}, 0, kWhite.Alpha(.2));

  Panel(g, kBar, radius, true, false);
  g.Text(kBar.x + 12, kBar.y + 21, Info(), 11, 1, kWhite, Canvas::kLeft);
}

Surface::Spot Surface::At(double x, double y) const {
  Spot s;
  const bool ready = doc_->where() == Document::Where::kReady;
  if (kLengthField.Has(x, y) && ready) { s.zone = kLength; return s; }
  if (kUndoField.Has(x, y)) { s.zone = kUndo; return s; }
  if (!kPattern.Has(x, y)) return s;
  const int row = static_cast<int>(std::floor((y - kY0) / kRow));
  if (row < 0 || row >= kPads) return s;
  s.pad = kPads - 1 - row;
  const double t = (x - kX0 - kNames_) / kGridW;
  if (t < 0) { s.zone = kNames; return s; }
  if (t >= 1 || !ready) return s;
  s.zone = kGrid;
  s.step = static_cast<int>(t * doc_->pattern().steps);
  return s;
}

void Surface::Down(double x, double y, int clicks) {
  const Spot s = At(x, y);
  held_ = s.zone;
  down_x_ = x;
  down_y_ = y;
  if (s.zone == kNothing && doc_->where() == Document::Where::kNoClip && kBar.Has(x, y)) doc_->CreateClip();
  if (s.zone == kNames || s.zone == kGrid) lane_ = s.pad;
  if (s.zone == kLength) {
    doc_->BeginEdit();
    if (clicks == 2) doc_->SetSteps(doc_->BarSteps());
    start_ = doc_->pattern().steps;
  }
  if (s.zone == kUndo) doc_->Undo();
  if (s.zone == kGrid) {
    doc_->BeginEdit();
    pad_ = s.pad;
    step_ = last_ = s.step;
    way_ = 0;
    was_ = doc_->pattern().base[s.pad][s.step].vel;
    if (!was_) doc_->SetNote(pad_, step_, kNewNote);
  }
  Touch();
}

void Surface::Drag(double x, double y) {
  const double dx = x - down_x_, dy = down_y_ - y;
  if (held_ == kLength) {
    const int most = std::min(kMaxSteps, doc_->BarSteps() * 8);
    doc_->SetSteps(std::min(most, std::max(2, start_ / 2 * 2 + 2 * static_cast<int>(std::lround((dx + dy) / 9)))));
  }
  if (held_ == kGrid) {
    if (!way_ && std::max(std::fabs(dx), std::fabs(dy)) > 5) way_ = std::fabs(dy) > std::fabs(dx) ? 1 : 2;
    if (way_ == 1) {
      const int v = std::min(127, std::max(1, (was_ ? was_ : kNewNote) + static_cast<int>(std::lround(dy * 1.8))));
      doc_->SetNote(pad_, step_, v);
      hint_ = "Velocity " + std::to_string(v);
    } else if (way_ == 2) {
      const int n = doc_->pattern().steps, to = std::min(n - 1, std::max(0, static_cast<int>(std::floor((x - kX0 - kNames_) / kGridW * n))));
      for (int i = last_;; i += to < last_ ? -1 : 1) {
        if (was_) doc_->SetNote(pad_, i, 0);
        else if (!doc_->pattern().base[pad_][i].vel) doc_->SetNote(pad_, i, kNewNote);
        if (i == to) break;
      }
      last_ = to;
    }
  }
  Touch();
}

void Surface::Up() {
  if (held_ == kGrid && was_ && !way_) doc_->SetNote(pad_, step_, 0);
  if (held_ == kGrid || held_ == kLength) doc_->EndEdit();
  held_ = kNothing;
  hint_.clear();
  Touch();
}

void Surface::Move(double x, double y) {
  const Spot s = At(x, y);
  std::string hint;
  if (s.zone == kLength) hint = "Pull up or down in eighths, all counting restarts at the end";
  if (s.zone == kUndo) hint = "Takes back the last step";
  if (s.zone == kGrid) hint = "Click sets or removes a note, drag up or down for velocity";
  if (s.zone == kNames) { const Pad& p = doc_->pads()[s.pad]; hint = p.exists && !p.name.empty() ? p.name : "Pad " + std::to_string(s.pad + 1) + (p.exists ? "" : " is empty"); }
  if (s.zone == hover_ && hint == hint_) return;
  hover_ = s.zone;
  hint_ = hint;
  Touch();
}

Surface::Cursor Surface::cursor() const {
  const Zone z = held_ != kNothing ? held_ : hover_;
  return z == kLength ? Cursor::kUpDown : z == kNothing ? Cursor::kArrow : Cursor::kHand;
}

}  // namespace rules
