// Rules - die Oberflaeche: Anordnung, Zeichnen und Bedienen, ohne zu wissen, in
// welchem Fenster. Gerechnet wird in 680 Punkten Breite, alles skaliert mit.
#pragma once
#include <string>

#include "core/document.h"
#include "ui/canvas.h"

namespace rules {

class Surface {
 public:
  static constexpr double kWidth = 680, kHeight = 418;
  enum class Cursor { kArrow, kHand, kUpDown };

  explicit Surface(Document* doc) : doc_(doc) {}
  void Paint(Canvas& g);
  void Down(double x, double y, int clicks);
  void Drag(double x, double y);
  void Up();
  void Move(double x, double y);
  void Leave() { hint_.clear(); hover_ = kNothing; Touch(); }
  Cursor cursor() const;
  unsigned revision() const { return revision_ + doc_->revision(); }
  int lane() const { return lane_; }

 private:
  enum Zone { kNothing, kLength, kUndo, kNames, kGrid };
  struct Spot { Zone zone = kNothing; int pad = 0, step = 0; };
  Spot At(double x, double y) const;
  std::string Info() const;
  void Panel(Canvas& g, const Rect& r, double radius, bool dark, bool lit);
  void Touch() { ++revision_; }

  Document* doc_;
  int lane_ = 6;
  Zone hover_ = kNothing, held_ = kNothing;
  std::string hint_;
  double down_x_ = 0, down_y_ = 0;
  int start_ = 0, pad_ = 0, step_ = 0, last_ = 0, was_ = 0, way_ = 0;   // way: 0 offen, 1 Lautstaerke, 2 malen
  unsigned revision_ = 0;
};

}  // namespace rules
