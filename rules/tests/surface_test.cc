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
    o << "<linearGradient id='g" << n << "' gradientUnits='userSpaceOnUse' x1='" << x - dx * h << "' y1='" << y - dy * h << "' x2='" << x + dx * h << "' y2='" << y + dy * h << "'><stop offset='0' stop-color='" << C(a) << "' stop-opacity='" << a.a << "'/><stop offset='1' stop-color='" << C(b) << "' stop-opacity='" << b.a << "'/></linearGradient>" << Box(r, k) << "fill='url(#g" << n << ")'/>\n";
  }
  void FadeBand(const Rect& r, double, const Color& c) override { Fill(r, 0, c); }
  void Stroke(const Rect& r, double k, double w, const Color& c) override { o << Box(r, k) << "fill='none' stroke='" << C(c) << "' stroke-opacity='" << c.a << "' stroke-width='" << w << "'/>\n"; }
  void Line(double a, double b, double c, double d, double w, const Color& k) override { o << "<line x1='" << a << "' y1='" << b << "' x2='" << c << "' y2='" << d << "' stroke='" << C(k) << "' stroke-opacity='" << k.a << "' stroke-width='" << w << "'/>\n"; }
  void Circle(double x, double y, double r, const Color& c) override { o << "<circle cx='" << x << "' cy='" << y << "' r='" << r << "' fill='" << C(c) << "'/>\n"; }
  void Arc(double x, double y, double r, double a, double b, double w, const Color& c) override {
    const double u = a * M_PI / 180, v = b * M_PI / 180;
    o << "<path d='M" << x + r * std::cos(u) << " " << y + r * std::sin(u) << "A" << r << " " << r << " 0 " << (b - a > 180) << " 1 " << x + r * std::cos(v) << " " << y + r * std::sin(v) << "' fill='none' stroke='" << C(c) << "' stroke-opacity='" << c.a << "' stroke-width='" << w << "'/>\n";
  }
  void Text(double x, double y, const std::string& s, double size, double sp, const Color& c, Align a) override {
    ++texts;
    o << "<text x='" << x << "' y='" << y << "' font-family='Helvetica,Arial,sans-serif' font-size='" << size << "' letter-spacing='" << sp << "' fill='" << C(c) << "' fill-opacity='" << c.a << "' text-anchor='" << (a == kCenter ? "middle" : a == kRight ? "end" : "start") << "' style='text-transform:uppercase'>" << s << "</text>\n";
  }
};

static double clock_ms = 0;
static void Pass(Surface& s, double ms) { for (; ms > 0; ms -= 10) s.Animate(clock_ms += 10); }
static void Shoot(Surface& s, const std::string& file, double wait = 1000) {
  Pass(s, wait);
  Svg g;
  s.Paint(g);
  Rect bar[2];
  double op = 0;
  const int n = s.Playhead(clock_ms, bar, &op);
  for (int i = 0; i < n; ++i) g.Fill(bar[i], 0, Color{1, 1, 1, op});
  std::ofstream(file) << "<svg xmlns='http://www.w3.org/2000/svg' width='1360' height='1476' viewBox='0 0 680 738'>" << g.o.str() << "</svg>";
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
  auto y = [](int pad) { return 44 + (15 - pad) * 17 + 8.5; };
  Pass(s, 500);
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
  s.Down(620, 17, 1); s.Up();
  CHECK(d.pattern().base[1][9].vel == 89, "UNDO");
  d.TakeOutgoing();
  s.Down(110, 17, 1); s.Drag(110, 17 + 27);
  CHECK(d.LengthText() == "13/8" && d.TakeOutgoing().empty(), "beim Ziehen nur Anzeige");
  s.Up();
  out = d.TakeOutgoing();
  CHECK(d.pattern().steps == 26 && d.LengthText() == "13/8" && !out.empty() && out[0] == "L 1 6.5", "Laenge ziehen in Achteln");
  s.Down(620, 17, 1); s.Up();
  CHECK(d.pattern().steps == 32 && d.LengthText() == "2 bars", "UNDO der Laenge");
  // --- Regeln bauen, nur mit der Maus ---
  s.Down(40, y(6), 1); s.Up();
  CHECK(s.lane() == 6, "Closed Hat gewaehlt");
  const double row = 340 + 28, pitch = 61;
  auto click = [&](double px, double py, int clicks = 1) { s.Move(px, py); s.Down(px, py, clicks); s.Up(); Pass(s, 20); };
  auto pull = [&](double px, double py, double up) { s.Move(px, py); s.Down(px, py, 1); for (int i = 1; i <= 8; ++i) s.Drag(px, py - up * i / 8); s.Up(); Pass(s, 20); };
  auto rules = [&]() -> const std::vector<Rule>& { return d.pattern().rules[6]; };
  click(100, row);
  CHECK(rules().size() == 1 && rules()[0].every == 3, "+ RULE");
  pull(176, row, 24); pull(274, row, 36); pull(406, row, 26);
  CHECK(rules()[0].every == 5 && rules()[0].start == 4 && rules()[0].amount == 20 && !rules()[0].relative, "Knoepfe ziehen: 5, 4, +20 absolut");
  click(330, row + 18); CHECK(rules()[0].relative, "Umschalter relativ");
  d.TakeOutgoing();
  const double tx = 20 + 505;
  s.Move(tx, row); s.Down(tx, row, 1); s.Drag(tx, row - 20); s.Drag(tx, row - 56);
  CHECK(d.pattern().rules[6][0].target == 10 && d.result().lane[10][3].heard >= 0 && d.TakeOutgoing().empty(), "MOVE ziehen: die Noten wandern sichtbar, der Clip bleibt");
  Shoot(s, dir + "/bild_move.svg", 100);
  s.Up();
  CHECK(rules()[0].target == 10 && !d.TakeOutgoing().empty(), "beim Loslassen klingt es");
  CHECK(d.result().lane[10][3].out.vel == 85, "Velocity 71 + 20 % = 85");
  click(100, row + pitch); click(60, row + pitch);
  CHECK(rules().size() == 2 && rules()[1].steps, "zweite Regel zaehlt Schritte");
  pull(176, row + pitch, 12); pull(406, row + pitch, 52);
  click(100, row + 2 * pitch); click(330, row + 2 * pitch - 18); pull(176, row + 2 * pitch, 48);
  CHECK(rules().size() == 3 && rules()[2].act == Rule::Act::kMute && rules()[2].every == 7, "dritte Regel: jede siebte raus");
  const int amount = rules()[2].amount;
  pull(406, row + 2 * pitch, 40); click(330, row + 2 * pitch + 18);
  CHECK(rules()[2].amount == amount && !rules()[2].relative, "bei MUTE sind Velocity und Umschalter gesperrt");

  // Gaeste: der Pedal Hat schickt zwei in die Closed Hat
  s.Down(40, y(8), 1); s.Up();
  for (int i = 2; i < 32; i += 4) click(x(i, 32), y(8));
  Rule from; from.every = 4; from.start = 2; from.amount = 20; from.target = 6;
  d.AddRule(8, from);
  s.Down(40, y(6), 1); s.Up();
  d.Receive("B 120", clock_ms); d.Receive("X 6", clock_ms);
  s.Leave();
  Shoot(s, dir + "/bild_clip.svg", 40);
  s.Move(150, row + 14); Shoot(s, dir + "/bild_regel.svg");
  s.Move(20 + 598, row + pitch + 12); Shoot(s, dir + "/bild_apply.svg");

  // Sortieren
  const int first = rules()[0].id;
  s.Move(30, row); s.Down(30, row, 1); s.Drag(30, row + 30); s.Drag(30, row + pitch); Pass(s, 60);
  Shoot(s, dir + "/bild_ziehen.svg", 60);
  s.Up(); Pass(s, 400);
  CHECK(rules()[1].id == first, "am Griff nach unten gezogen");
  click(620, 17); CHECK(rules()[0].id == first, "UNDO ordnet zurueck");
  s.Down(30, row, 1); s.Drag(130, row); s.Drag(200, row); s.Up();
  CHECK(rules().size() == 2, "zur Seite gezogen: weg");
  click(620, 17); CHECK(rules().size() == 3, "UNDO holt sie zurueck");

  // BYPASS, DUMP, APPLY
  click(20 + 598, row - 12); CHECK(rules()[0].off, "BYPASS");
  Shoot(s, dir + "/bild_bypass.svg");
  click(20 + 598, row + 12); CHECK(rules().size() == 2, "DUMP an der Stelle von APPLY");
  click(620, 17); click(620, 17); CHECK(rules().size() == 3 && !rules()[0].off, "UNDO beides");
  auto sound = [&] { std::string t; for (auto& c : d.result().lane[6]) t += std::to_string(c.out.vel) + " "; return t; };
  const std::string before = sound();
  s.Move(20 + 598, row + pitch + 12); s.Down(20 + 598, row + pitch + 12, 1); s.Up();
  Pass(s, 150); Shoot(s, dir + "/bild_abkuehlen.svg", 60);
  CHECK(rules().size() == 1 && sound() == before, "APPLY nimmt die Regel darueber mit und klingt gleich");
  Pass(s, 1500);
  click(620, 17); CHECK(rules().size() == 3, "UNDO");

  // Die Zeile GUESTS FROM
  const double gy = 340 + 5 * pitch + 18;
  auto guest = [&]() -> const Rule& { return d.pattern().rules[8][0]; };
  click(20 + 478, gy); CHECK(guest().mute && d.result().lane[6][6].heard < 0 && d.result().lane[8][6].out.vel == 0, "MUTE: die Gaeste schweigen und bleiben weg");
  click(20 + 478, gy); click(20 + 542, gy); CHECK(guest().off && d.result().lane[8][6].out.vel > 0, "BYPASS: sie gehen nach Hause");
  Shoot(s, dir + "/bild_gast.svg");
  click(20 + 542, gy); click(20 + 600, gy); CHECK(d.pattern().rules[8].empty(), "DUMP");
  click(620, 17); click(20 + 418, gy); CHECK(d.pattern().rules[8].empty() && d.pattern().base[6][6].vel > 0 && d.pattern().base[8][6].vel == 0, "APPLY schreibt in beiden Lanes fest");
  Pass(s, 1000); click(620, 17);
  click(20 + 160, gy); s.Down(20 + 160, gy, 2); s.Up(); CHECK(s.lane() == 8, "Doppelklick auf den Namen springt in die Lane");

  // Pads ausblenden
  d.Receive("O show 1", clock_ms); s.Leave(); Pass(s, 50);
  s.Down(40, 44 + 18.1 * 14.5, 1); s.Up(); CHECK(s.lane() == 0, "nur Pads mit Klang: 15 hoehere Zeilen");
  d.Receive("O show 2", clock_ms); s.Leave(); Pass(s, 50);
  Shoot(s, dir + "/bild_benutzt.svg");
  d.Receive("O show 0", clock_ms); s.Leave(); Pass(s, 50);
  for (int i = 0; i < 8; ++i) click(100, 340 + 28 + i * pitch);
  CHECK(d.pattern().rules[0].size() == 5, "hoechstens fuenf Regeln");

  // Wildes Klicken und Ziehen
  unsigned seed = 5;
  auto rnd = [&](int n) { seed = seed * 1103515245 + 12345; return static_cast<int>(seed / 65536 % static_cast<unsigned>(n)); };
  for (int i = 0; i < 6000; ++i) {
    const double px = rnd(690) - 5, py = rnd(750) - 5;
    s.Move(px, py); s.Down(px, py, 1 + rnd(2));
    for (int k = rnd(4); k > 0; --k) { s.Drag(px + rnd(200) - 100, py + rnd(200) - 100); if (rnd(3) == 0) Pass(s, 10); }
    s.Up();
    if (rnd(5) == 0) { Svg g; Pass(s, 10); s.Paint(g); }
    if (rnd(40) == 0) d.Receive("O show " + std::to_string(rnd(3)), clock_ms);
  }
  { Document again; CHECK(again.Load(d.Save()), "6000 wilde Bedienungen ueberstanden, Zustand bleibt lesbar"); }
  s.Down(-5, -5, 1); s.Drag(9999, 9999); s.Up(); s.Down(660, 340, 1); s.Up();
  CHECK(true, "Klicks daneben schaden nicht");
  return DONE();
}
