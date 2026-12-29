// Rules - womit gezeichnet wird. Die Oberflaeche kennt nur diese Handvoll
// Formen; auf dem Mac zeichnet sie Core Graphics, im Test entsteht ein SVG.
#pragma once
#include <string>

namespace rules {

struct Color { double r = 1, g = 1, b = 1, a = 1; Color Alpha(double x) const { return {r, g, b, a * x}; } };
Color Hsl(double h, double s, double l);                        // Grad, 0..1, 0..1
struct Rect { double x = 0, y = 0, w = 0, h = 0; bool Has(double px, double py) const { return px >= x && py >= y && px < x + w && py < y + h; } };

class Canvas {
 public:
  enum Align { kLeft, kCenter, kRight };
  virtual ~Canvas() = default;
  virtual void Fill(const Rect& r, double radius, const Color& c) = 0;
  virtual void Gradient(const Rect& r, double radius, const Color& from, const Color& to, double css_angle) = 0;
  virtual void FadeBand(const Rect& r, double fade, const Color& c) = 0;    // oben und unten weich
  virtual void Stroke(const Rect& r, double radius, double width, const Color& c) = 0;
  virtual void Line(double x1, double y1, double x2, double y2, double width, const Color& c) = 0;
  virtual void Circle(double x, double y, double radius, const Color& c) = 0;
  virtual void Arc(double x, double y, double radius, double from_deg, double to_deg, double width, const Color& c) = 0;   // 0 = rechts, im Uhrzeigersinn
  virtual void Text(double x, double baseline, const std::string& utf8, double size, double spacing, const Color& c, Align a) = 0;  // immer in Grossbuchstaben
};

}  // namespace rules
