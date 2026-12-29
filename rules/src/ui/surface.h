// Rules - die Oberflaeche: Anordnung, Zeichnen und Bedienen, ohne zu wissen, in
// welchem Fenster. Gerechnet wird in 680 Punkten Breite, alles skaliert mit.
#pragma once
#include <string>
#include <vector>

#include "core/document.h"
#include "ui/canvas.h"

namespace rules {

class Surface {
 public:
  static constexpr double kWidth = 680, kHeight = 738;
  enum class Cursor { kArrow, kHand, kUpDown, kGrab };

  explicit Surface(Document* doc) : doc_(doc) {}
  void Paint(Canvas& g);
  // Ein Bild weiter; danach sagt revision(), ob neu gezeichnet werden muss.
  void Animate(double now_ms);
  // Wo der Positionsbalken gerade steht: 0, 1 oder (am Rand umgebrochen) 2 Rechtecke.
  int Playhead(double now_ms, Rect out[2], double* opacity) const;

  void Down(double x, double y, int clicks);
  void Drag(double x, double y);
  void Up();
  void Move(double x, double y);
  void Leave();
  Cursor cursor() const;
  unsigned revision() const { return revision_ + doc_->revision(); }
  int lane() const { return lane_; }

 private:
  enum Zone { kNothing, kLength, kUndo, kNames, kGrid, kBar, kAdd, kRow, kGrip, kMode, kEvery, kStart, kMute, kVelocity, kRelative, kAmount, kTarget, kBypass, kApply,
              kGuest, kMoreGuests, kGuestApply, kGuestMute, kGuestBypass, kGuestDump };
  struct Spot { Zone zone = kNothing; int pad = 0, step = 0, rule = 0; };
  struct RowView { Rule rule; double y = 0, x = 0, alpha = 0; int of = 0; bool leaving = false; };   // was von einer Regel zu sehen ist
  struct GuestRef { int pad; Rule rule; };
  struct Chip { Rect box; int rule; };

  Spot At(double x, double y);
  std::string Info() const;
  std::string What(const Rule& r, int pad) const;
  std::string Name(int pad) const;
  std::string Label(int pad) const;
  const Rule* Find(int id, int* pad = nullptr) const;
  std::vector<GuestRef> Guests() const;
  std::vector<Chip> Chips(bool* more) const;
  void Lanes();                                   // welche Pads gerade eine Zeile haben
  int LaneRow(int pad) const;
  void Sync(bool still);                          // Zeilen an die Regeln der Lane angleichen
  void Choose(int pad);
  void Hint(const Spot& s);
  int Highlight() const;                          // Regel, deren Noten hervorgehoben werden
  bool Baking(int rule) const;                    // wuerde bei APPLY mitgehen
  void DoApply(int pad, int rule);

  void Panel(Canvas& g, const Rect& r, double radius, bool dark, int lit, bool fill = true);
  void Button(Canvas& g, const Rect& r, const std::string& text, bool on, bool off, bool lit);
  void Knob(Canvas& g, double x, double y, int kind, const Rule& r, bool off, bool lit);
  void PaintPattern(Canvas& g);
  void PaintRow(Canvas& g, const RowView& v);
  void PaintGuests(Canvas& g);
  void Touch() { ++revision_; }

  Document* doc_;
  int lane_ = 6;
  Spot hover_, held_;
  std::string hint_;
  double down_x_ = 0, down_y_ = 0;
  int start_ = 0, step_ = 0, last_ = 0, was_ = 0, way_ = 0;     // way: 0 offen, 1 Lautstaerke, 2 malen
  Rule grabbed_;                                                // Stand beim Anfassen
  double grab_y_ = 0;
  bool out_ = false;                                            // Zeile zur Seite gezogen
  std::vector<int> lanes_;                                      // Pads von oben nach unten
  std::vector<RowView> rows_;
  int rows_lane_ = -1, guest_ = 0, first_guest_ = 0;
  std::vector<std::pair<int, int>> cooling_, fading_;           // Noten, die gerade weiss werden; Umrisse, die verschwinden
  std::vector<int> fading_vel_;
  double cool_ = 0;                                             // 1 = eben festgeschrieben, 0 = fertig
  double last_ms_ = 0;
  unsigned seen_ = 0;                                           // Dokumentstand der Zeilen
  unsigned revision_ = 0;
};

}  // namespace rules
