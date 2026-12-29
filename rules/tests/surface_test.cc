// Bedient die Oberflaeche mit einer gedachten Maus und zeichnet sie als SVG.
#include <cmath>
#include <fstream>
#include <sstream>

#include "check.h"
#include "ui/surface.h"

using namespace rules;

class Svg : public Canvas {
 public:
  std::ostringstream o;
  int n = 0, texts = 0;
  static std::string C(const Color& c) { std::ostringstream s; s << "rgb(" << std::lround(c.r * 255) << "," << std::lround(c.g * 255) << "," << std::lround(c.b * 255) << ")"; return s.str(); }
  std::string Box(const Rect& r, double k) { std::ostringstream s; s << "<rect x='" << r.x << "' y='" << r.y << "' width='" << r.w << "' height='" << r.h << "' rx='" << k << "' "; return s.str(); }
  void Fill(const Rect& r, double k, const Color& c) override { o << Box(r, k) << "fill='" << C(c) << "' fill-opacity='" << c.a << "'/>\n"; }
  void Gradient(const Rect& r, double k, const Color& a, const Color& b, double angle) override {
    const double t = angle * M_PI / 180, dx = std::sin(t), dy = -std::cos(t), h = (std::fabs(r.w * dx) + std::fabs(r.h * dy)) / 2, x = r.x + r.w / 2, y = r.y + r.h / 2;
    ++n;
    o << "<linearGradient id='g" << n << "' gradientUnits='userSpaceOnUse' x1='" << x - dx * h << "' y1='" << y - dy * h << "' x2='" << x + dx * h << "' y2='" << y + dy * h << "'><stop offset='0' stop-color='" << C(a) << "'/><stop offset='1' stop-color='" << C(b) << "'/></linearGradient>" << Box(r, k) << "fill='url(#g" << n << ")'/>\n";
  }
  void FadeBand(const Rect& r, double, const Color& c) override { Fill(r, 0, c); }
  void Stroke(const Rect& r, double k, double w, const Color& c) override { o << Box(r, k) << "fill='none' stroke='" << C(c) << "' stroke-opacity='" << c.a << "' stroke-width='" << w << "'/>\n"; }
  void Line(double a, double b, double c, double d, double w, const Color& k) override { o << "<line x1='" << a << "' y1='" << b << "' x2='" << c << "' y2='" << d << "' stroke='" << C(k) << "' stroke-opacity='" << k.a << "' stroke-width='" << w << "'/>\n"; }
  void Circle(double x, double y, double r, const Color& c) override { o << "<circle cx='" << x << "' cy='" << y << "' r='" << r << "' fill='" << C(c) << "'/>\n"; }
  void Text(double x, double y, const std::string& s, double size, double sp, const Color& c, Align a) override {
    ++texts;
    o << "<text x='" << x << "' y='" << y << "' font-family='Helvetica,Arial,sans-serif' font-size='" << size << "' letter-spacing='" << sp << "' fill='" << C(c) << "' fill-opacity='" << c.a << "' text-anchor='" << (a == kCenter ? "middle" : a == kRight ? "end" : "start") << "' style='text-transform:uppercase'>" << s << "</text>\n";
  }
};

static void Shoot(Surface& s, const std::string& file) {
  Svg g;
  s.Paint(g);
  std::ofstream(file) << "<svg xmlns='http://www.w3.org/2000/svg' width='1360' height='836' viewBox='0 0 680 418'>" << g.o.str() << "</svg>";
}

int main(int argc, char** argv) {
  const std::string dir = argc > 1 ? argv[1] : ".";
  Document d;
  Surface s(&d);
  Shoot(s, dir + "/bild_wartet.svg");
  double t = 0;
  auto say = [&](const std::string& l) { d.Receive(l, t); };
  say("H 1 0.1"); say("T 1 Drums"); say("M 4 4"); say("X -1");
  const char* names[kPads] = {"Kick", "Rimshot", "Snare Tight", "Clap", "Snare Brush", "Floor Tom", "Closed Hat", "Low Tom", "Pedal Hat", "Mid Tom", "Open Hat", "High Tom", "Cowbell", "Crash Cymbal", "", "Ride Cymbal"};
  for (int i = 0; i < kPads; ++i) say("P " + std::to_string(i) + (names[i][0] ? " 1 " : " 0 ") + names[i]);
  say("C 1 1 0 Beat"); say("L 1 8.0000");
  for (int i = 0; i < 32; ++i) { say("N 1 6 " + std::to_string(i) + " 71 0.2500"); if (i % 4 == 0) say("N 1 0 " + std::to_string(i) + " 120 0.2500"); if (i % 8 == 4) say("N 1 2 " + std::to_string(i) + " 118 0.2500"); }
  say("E 1");
  CHECK(d.where() == Document::Where::kReady && d.TakeOutgoing().empty(), "geladen, ohne etwas zu schreiben");

  auto x = [](int step, int n) { return 124 + 524.0 / n * (step + .5); };
  auto y = [](int pad) { return 64 + (15 - pad) * 17 + 8.5; };
  s.Move(x(3, 32), y(1)); s.Down(x(3, 32), y(1), 1); s.Up();
  auto out = d.TakeOutgoing();
  CHECK(out.size() == 1 && out[0] == "S 1 1 3 89 0.2500", "Klick setzt eine Note und schreibt sie in den Clip");
  CHECK(s.lane() == 1, "und waehlt die Lane");
  s.Down(x(3, 32), y(1), 1); s.Drag(x(3, 32), y(1) - 10); s.Drag(x(3, 32), y(1) - 15); s.Up();
  CHECK(d.pattern().base[1][3].vel == 116, "hochziehen macht lauter");
  s.Down(x(8, 32), y(1), 1); s.Drag(x(9, 32), y(1)); s.Drag(x(12, 32), y(1)); s.Up();
  int n = 0; for (auto& c : d.pattern().base[1]) n += c.vel > 0;
  CHECK(n == 6, "seitlich ziehen malt durch");
  s.Down(x(9, 32), y(1), 1); s.Up();
  CHECK(d.pattern().base[1][9].vel == 0, "Klick auf eine Note loescht sie");
  d.TakeOutgoing();
  s.Down(620, 27, 1); s.Up();
  CHECK(d.pattern().base[1][9].vel == 89, "UNDO");
  d.TakeOutgoing();
  s.Down(120, 27, 1); s.Drag(120, 27 + 27); s.Up();
  out = d.TakeOutgoing();
  CHECK(d.pattern().steps == 26 && d.LengthText() == "13/8" && !out.empty() && out[0] == "L 1 6.5", "Laenge ziehen in Achteln");
  s.Down(620, 27, 1); s.Up();
  CHECK(d.pattern().steps == 32 && d.LengthText() == "2 bars", "UNDO der Laenge");
  Rule r; r.every = 5; r.start = 4; r.amount = 20; r.target = 10;
  d.AddRule(6, r);
  say("X 6");
  s.Move(40, y(6)); s.Leave(); s.Down(40, y(6), 1); s.Up();
  Shoot(s, dir + "/bild_clip.svg");
  Svg g; s.Paint(g);
  CHECK(g.texts == 16 + 5, "alle Namen und Felder gezeichnet");
  s.Down(-5, -5, 1); s.Drag(9999, 9999); s.Up(); s.Down(660, 340, 1); s.Up();
  CHECK(true, "Klicks daneben schaden nicht");
  return DONE();
}
