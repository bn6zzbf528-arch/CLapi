// Rules - das Dokument: haelt fuer jeden Clip Pattern und Regeln, versteht die
// Zeilen der Extension und sorgt dafuer, dass der Clip in Bitwig immer genau das
// enthaelt, was klingt. Laeuft nur im Hauptthread.
#pragma once
#include <array>
#include <map>
#include <string>
#include <vector>

#include "core/pattern.h"

namespace rules {

struct Pad { bool exists = false; std::string name, label; };   // label = gekuerzt fuer die Lane

class Document {
 public:
  enum class Where { kOffline, kOtherTrack, kNoDrums, kNoClip, kReady };
  Document() { result_ = Run(pattern_, options_); }

  // --- Leitung ---
  void Connected(bool on);
  void Receive(const std::string& line, double now_ms);
  void Tick(double now_ms);                       // regelmaessig, z. B. alle 50 ms
  std::vector<std::string> TakeOutgoing();

  // --- Zustand fuer die Anzeige ---
  Where where() const;
  // Solange etwas nur gezeigt wird (Laenge oder Move beim Ziehen), sehen alle die Vorschau.
  const Pattern& pattern() const { return preview_ ? shown_ : pattern_; }
  const Result& result() const { return preview_ ? shown_result_ : result_; }
  const std::array<Pad, kPads>& pads() const { return pads_; }
  const Options& options() const { return options_; }
  int Look(const std::string& key, int fallback) const;
  void Remember(const std::string& key, int value) { settings_[key] = value; }   // wird mitgespeichert
  double PlayPosition(double now_ms) const;       // in Schritten, fliessend; -1 = steht
  int meter_num() const { return num_; }
  int meter_den() const { return den_; }
  int BarSteps() const { return std::max(1, num_ * 16 / std::max(1, den_)); }
  std::string LengthText() const;                 // "2 BARS" oder "13/8"
  const std::string& track() const { return track_; }
  const std::string& own_track() const { return own_track_; }
  bool CanUndo() const { return !undo_.empty(); }
  unsigned revision() const { return revision_; } // aendert sich, wenn neu gezeichnet werden soll

  // --- Bedienung ---
  void SetOwnTrack(const std::string& name);      // die Spur, auf der das Plugin sitzt; leer = unbekannt
  void BeginEdit();                               // alles bis EndEdit ist ein Undo-Schritt
  void EndEdit();
  void SetNote(int pad, int step, int vel);       // 0 loescht
  void SetSteps(int steps);
  void PreviewSteps(int steps);                   // nur zeigen, Bitwig erfaehrt nichts
  void PreviewRule(int pad, const Rule& r);
  void EndPreview() { if (preview_) { preview_ = false; Touch(); } }
  int AddRule(int pad, Rule r);                   // Nummer der neuen Regel oder 0
  void OrderRule(int pad, int id, int to);
  void ChangeRule(int pad, const Rule& r);
  void RemoveRule(int pad, int id);
  void ApplyRule(int pad, int id);
  void Undo();
  void CreateClip();                              // im gewaehlten leeren Slot

  std::string Save() const;
  bool Load(const std::string& text);
  bool TakeDirty() { const bool d = dirty_; dirty_ = false; return d; }

 private:
  struct Slot {                                   // ein Rasterfeld im Clip
    Note want, seen;
    double wrote = -1e9, reported = -1e9;
    int tries = 0;
  };
  static bool Same(const Note& a, const Note& b);
  void Snapshot(double now);
  void Recheck();
  void Refresh();                                 // Regeln rechnen, Unterschiede an den Clip
  void Push(int pad, int step);
  void AdoptNote(int pad, int step, const Note& n);
  void SendLength();
  void Touch() { ++revision_; }
  void Changed() { dirty_ = true; orig_steps_ = 0; Refresh(); }
  void Names();
  void KeepUndo(const Pattern& before);

  bool online_ = false, drums_ = false, clip_ = false, loading_ = false, foreign_ = false, dirty_ = false;
  int gen_ = -1, scene_ = -1, playing_ = -1, num_ = 4, den_ = 4, next_id_ = 1;
  unsigned revision_ = 0;
  std::string track_, own_track_;
  std::array<Pad, kPads> pads_;
  std::map<std::string, int> settings_;
  Options options_;
  Pattern pattern_, before_, original_;
  int orig_steps_ = 0;                            // >0: Laenge wird gerade verstellt, original_ gilt
  bool editing_ = false, preview_ = false;
  Pattern shown_;
  Result shown_result_;
  double phase_ = 0, phase_at_ = 0, bpm_ = 120;   // geglaettete Abspielposition
  Result result_;
  std::map<int, Pattern> clips_;                  // je Szene; der offene steht in pattern_
  std::vector<Pattern> undo_;
  std::array<std::array<Slot, kMaxSteps>, kPads> grid_;
  double want_beats_ = 0, seen_beats_ = 0, len_wrote_ = -1e9, len_reported_ = -1e9, now_ = 0;
  int len_tries_ = 0;
  bool known_ = false;                            // war der Clip beim Oeffnen schon bekannt?
  Pattern arrived_;                               // so kannten wir ihn da
  double arrived_at_ = -1e9;
  std::vector<std::string> out_;
};

// Kuerzt die Namen eines Drumsets auf Lane-Breite; ein gemeinsamer Anfang faellt weg.
std::array<std::string, kPads> ShortNames(const std::array<Pad, kPads>& pads, size_t limit);

}  // namespace rules
