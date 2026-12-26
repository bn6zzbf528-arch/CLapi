// CLapi - die "Partitur": alles, was gespielt wird, als reine Zahlen.
// Die Oberflaeche (ui/index.html) schickt sie als Text, hier wird sie
// gelesen und ausgewertet. Die Formeln sind dieselben wie in der Oberflaeche;
// tests/core_test.cc vergleicht beide.
//
// Zeiteinheit ueberall: Sechzehntel. t = 0 ist der Anfang von Takt 1.
#pragma once
#include <memory>
#include <string>
#include <vector>

namespace clapi {

struct Layer {          // eine zyklische Kurve (Contour, LFO, Steps ...)
  double length = 16;   // Zykluslaenge
  double unit = 4;      // Schrittweite, wenn "Steps" an ist
  double depth = 1;
  bool steps = false;
  std::vector<float> values;
  double At(double t) const;
};

struct Event {          // Perc oder Hold in der Volume-Lane
  bool hold = false;
  double s = 0, e = 1, level = 1;
  double r = 0;         // Perc: Anteil des Attacks
  double A = 0, D = 0;  // Hold: Attack- und Decay-Zeit
  double ca = 0, cd = 0;
  int perc = -1;        // Hold: folgt dem Attack dieses Percs (-1 = keinem)
  double Peak() const { return hold ? s + A : s + r * (e - s); }
};

struct Hit { double pos = 0; int key = 36; double velocity = .8, length = .5; };

struct Score {
  enum class Output { kCurves, kDrums } output = Output::kCurves;
  bool mpe = false, volume_curve = true;
  double base = 48, glide_ms = 0, overshoot = 0;
  std::vector<Layer> layers;
  double amp_length = 64, smooth_rise = 0, smooth_fall = 0;
  std::vector<Event> events;   // sortiert nach Start
  double drum_length = 64;
  std::vector<Hit> hits;       // sortiert nach Position

  static std::unique_ptr<Score> Parse(const std::string& text);

  double PitchAt(double t) const;    // Summe aller Kurven in Halbtoenen (MIDI)
  double VolumeAt(double t) const;   // 0 .. 1.5, der hoehere Wert gewinnt
  double LevelAtStart(double t) const;   // hoechster Pegel der Ereignisse, die bei t beginnen

  double Cycle() const { return output == Output::kCurves ? amp_length : drum_length; }
  double NextStart(double after) const;  // naechster Anschlag nach "after" (unendlich, wenn keiner)
  double CoveredUntil(double t) const;   // so lange klingt es ab t ohne Luecke (t selbst, wenn still)

 private:
  std::vector<double> starts_;           // verschiedene Anschlaege innerhalb eines Zyklus
  double EventRaw(const Event& ev, double t) const;
  double EventValue(const Event& ev, double t) const;
  void Prepare();
};

}  // namespace clapi
