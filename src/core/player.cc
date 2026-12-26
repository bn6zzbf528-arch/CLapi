#include "core/player.h"

#include <algorithm>
#include <cmath>

namespace clapi {
namespace {
constexpr double kJump = .02;          // ab dieser Abweichung gilt es als Sprung (Sechzehntel)
constexpr double kBehind = 1e-4;
constexpr double kTickSeconds = .002;  // so fein werden Tonhoehe und Lautstaerke nachgefuehrt
}

void Player::SetScore(const Score* score) {
  const bool kind_changed = score_ && score && score_->output != score->output;
  score_ = score;
  if (!playing_ || !score_) return;
  // Was hinter der Abspielposition neu eingefuegt wurde, wird nicht nachgeholt.
  last_start_ = std::max(last_start_, expected_ - kBehind);
  tick_ = 0;
  for (Voice& v : voices_) {
    if (!v.on) continue;
    if (kind_changed) v.end = expected_;
    else if (score_->output == Score::Output::kCurves) v.end = score_->CoveredUntil(expected_);
  }
}

void Player::Release(Voice& v, uint32_t frame, Sink& sink) {
  if (!v.on) return;
  v.on = false;
  sink.NoteOff(frame, v.id, v.key);
}

void Player::Stop(uint32_t frame, Sink& sink) {
  for (Voice& v : voices_) Release(v, frame, sink);
  playing_ = false;
}

void Player::Follow(double pos, double steps, double inc) {
  if (score_->glide_ms <= 0 || inc <= 0) { line_ = score_->PitchAt(pos + steps); speed_ = 0; return; }
  const double T = score_->glide_ms / 1000, w = 4 / T, z = 1 - .92 * score_->overshoot;
  const double seconds = steps / inc / rate_;
  const int n = std::max(1, static_cast<int>(std::ceil(seconds / (T / 30))));
  const double dt = seconds / n, dp = steps / n;
  for (int i = 0; i < n; ++i) {
    const double x = score_->PitchAt(pos + i * dp);
    speed_ += (w * w * (x - line_) - 2 * z * w * speed_) * dt;
    line_ += speed_ * dt;
  }
}

void Player::Jump(double pos, double inc) {
  last_start_ = pos - kBehind;
  tick_ = 0;
  // Einschwingen lassen, damit die Linie so ankommt, als haette sie schon gespielt
  const double lead = 16 * score_->glide_ms / 1000 * rate_ * inc;
  line_ = score_->PitchAt(pos - lead);
  speed_ = 0;
  if (lead > 0) Follow(pos - lead, lead, inc);
}

void Player::Start(double at, uint32_t frame, Sink& sink) {
  if (score_->output == Score::Output::kCurves) {
    Voice& v = voices_[0];
    Release(v, frame, sink);
    if (score_->glide_ms <= 0) line_ = score_->PitchAt(at);
    v.on = true;
    v.id = next_id_++;
    v.key = std::min(127, std::max(0, static_cast<int>(std::lround(score_->PitchAt(at)))));
    v.end = score_->CoveredUntil(at);
    sent_tuning_ = line_ - v.key;
    sent_volume_ = score_->VolumeAt(at);
    const double velocity = score_->volume_curve ? .8 : std::min(1.0, score_->LevelAtStart(at));
    sink.NoteOn(frame, v.id, v.key, velocity, sent_tuning_, score_->volume_curve ? sent_volume_ : 1);
    return;
  }
  const double len = score_->drum_length;
  const double u = at - std::floor((at + 1e-6) / len) * len;
  for (const Hit& h : score_->hits) {
    if (std::fabs(h.pos - u) > 1e-5) continue;
    Voice* slot = nullptr;
    for (Voice& v : voices_) {
      if (v.on && v.key == h.key) Release(v, frame, sink);   // gleiche Taste: neu anschlagen
      if (!v.on && !slot) slot = &v;
    }
    if (!slot) { slot = &voices_[0]; Release(*slot, frame, sink); }
    slot->on = true;
    slot->id = next_id_++;
    slot->key = h.key;
    slot->end = at + h.length;
    sink.NoteOn(frame, slot->id, h.key, h.velocity, 0, 1);
  }
}

void Player::Update(double pos, uint32_t frame, bool force, Sink& sink) {
  Voice& v = voices_[0];
  if (!v.on || score_->output != Score::Output::kCurves) return;
  const double tuning = line_ - v.key;
  if (force || std::fabs(tuning - sent_tuning_) > .005) {
    sent_tuning_ = tuning;
    sink.Tuning(frame, v.id, v.key, tuning);
  }
  if (!score_->volume_curve) return;
  const double volume = score_->VolumeAt(pos);
  if (force || std::fabs(volume - sent_volume_) > .002) {
    sent_volume_ = volume;
    sink.Volume(frame, v.id, v.key, volume);
  }
}

void Player::Play(double pos, double inc, uint32_t first, uint32_t frames, Sink& sink) {
  if (!score_ || inc <= 0) { Stop(first, sink); return; }
  if (!playing_ || std::fabs(pos - expected_) > kJump) {
    Stop(first, sink);
    playing_ = true;
    Jump(pos, inc);
  }
  const uint32_t tick_len = std::max<uint32_t>(16, static_cast<uint32_t>(rate_ * kTickSeconds));
  // Bruchteile eines Samples Abweichung duerfen keinen Anschlag verschieben
  auto frames_until = [inc](double from, double to) -> double { return std::ceil((to - from) / inc - 1e-3); };
  uint32_t i = 0;
  while (i < frames) {
    const double p = pos + i * inc;
    const uint32_t f = first + i;
    for (Voice& v : voices_) if (v.on && frames_until(p, v.end) <= 0) Release(v, f, sink);
    double next = score_->NextStart(last_start_ + 1e-6);
    while (frames_until(p, next) <= 0) {
      last_start_ = next;
      Start(next, f, sink);
      next = score_->NextStart(last_start_ + 1e-6);
    }
    if (tick_ == 0) { Update(p, f, false, sink); tick_ = tick_len; }
    double d = std::min<double>(frames - i, tick_);
    d = std::min(d, frames_until(p, next));
    for (const Voice& v : voices_) if (v.on) d = std::min(d, frames_until(p, v.end));
    const uint32_t n = std::max<uint32_t>(1, static_cast<uint32_t>(d));
    if (score_->output == Score::Output::kCurves) Follow(p, n * inc, inc);
    tick_ -= std::min(tick_, n);
    i += n;
  }
  expected_ = pos + frames * inc;
}

}  // namespace clapi
