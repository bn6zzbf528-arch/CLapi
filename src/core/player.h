// CLapi - der Spieler: macht aus der Partitur sample-genaue Noten.
// Weiss nichts von CLAP oder Bitwig; die Ausgabe geht an einen "Sink".
#pragma once
#include <cstdint>
#include <array>

#include "core/score.h"

namespace clapi {

class Sink {
 public:
  virtual ~Sink() = default;
  virtual void NoteOn(uint32_t frame, int32_t id, int key, double velocity, double tuning, double volume) = 0;
  virtual void NoteOff(uint32_t frame, int32_t id, int key) = 0;
  virtual void Tuning(uint32_t frame, int32_t id, int key, double semitones) = 0;
  virtual void Volume(uint32_t frame, int32_t id, int key, double volume) = 0;
};

class Player {
 public:
  void SetSampleRate(double rate) { rate_ = rate; }
  // Neue Partitur waehrend des Spielens: Position und klingende Note bleiben.
  void SetScore(const Score* score);
  // Spielt "frames" Samples ab Position pos (Sechzehntel), Schritt inc pro Sample.
  void Play(double pos, double inc, uint32_t first_frame, uint32_t frames, Sink& sink);
  void Stop(uint32_t frame, Sink& sink);
  double position() const { return expected_; }

 private:
  struct Voice { bool on = false; int32_t id = 0; int key = 0; double end = 0; };
  void Jump(double pos, double inc);
  void Start(double at, uint32_t frame, Sink& sink);
  void Release(Voice& v, uint32_t frame, Sink& sink);
  void Follow(double pos, double steps, double inc);   // Traegheit / Ueberschwingen
  void Update(double pos, uint32_t frame, bool force, Sink& sink);

  const Score* score_ = nullptr;
  double rate_ = 48000;
  bool playing_ = false;
  double expected_ = 0, last_start_ = 0;
  double line_ = 0, speed_ = 0;                        // Ist-Linie
  double sent_tuning_ = 0, sent_volume_ = 0;
  uint32_t tick_ = 0;
  int32_t next_id_ = 1;
  std::array<Voice, 32> voices_;                       // Kurven: nur Stimme 0
};

}  // namespace clapi
