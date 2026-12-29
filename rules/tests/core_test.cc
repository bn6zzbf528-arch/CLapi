#include <algorithm>
#include <cmath>
#include <string>

#include "check.h"
#include "core/document.h"

using namespace rules;

static std::string Row(const Result& r, int pad, int n) {
  std::string s;
  for (int i = 0; i < n; ++i) { const Cell& c = r.lane[pad][i]; s += c.out.vel ? (c.heard >= 0 ? 'G' : 'x') : c.ghost ? 'o' : '.'; }
  return s;
}
static Rule Make(int id, bool steps, int every, int start, int amount, int target = -1) { Rule r; r.id = id; r.steps = steps; r.every = every; r.start = start; r.amount = amount; r.relative = true; r.target = target; return r; }

int main() {
  Options o;
  Pattern p;
  for (int i = 0; i < 32; ++i) p.base[6][i].vel = 71;
  p.base[10][13].vel = p.base[10][29].vel = 120;

  // Dasselbe Beispiel wie in der Skizze
  p.rules[6] = {Make(1, false, 5, 4, 20, 10), Make(2, true, 4, 3, 40), Make(3, false, 7, 3, 0)};
  p.rules[6][2].act = Rule::Act::kMute;
  Result r = Run(p, o);
  CHECK(Row(r, 6, 32) == "xxooxxxxoxxoxoxxxxoxoxxoxxxxooxx", "drei Regeln nacheinander wie in der Skizze");
  CHECK(Row(r, 10, 32) == "...G....G....x....G....G....Gx..", "Gaeste in der Open Hat, die lautere eigene bleibt");
  CHECK(r.lane[10][13].guests.size() == 1 && r.lane[10][13].heard < 0, "der leise Gast ist bekannt, aber stumm");
  CHECK(r.lane[6][6].out.vel == 99, "Velocity +40 % von 71 = 99");
  o.seat = 1; CHECK(Run(p, o).lane[10][13].out.vel == 85, "Option: Gast gewinnt");
  o.seat = 0;

  auto by = [&](int vel, int amount, bool relative) { Rule x; x.amount = amount; x.relative = relative; return ChangeVelocity(vel, x, o); };
  CHECK(by(100, 50, true) == 127 && by(20, 50, true) == 30 && by(20, -100, true) == 1, "relativ, an den Grenzen gekappt, nie 0");
  CHECK(by(20, 50, false) == 70 && by(100, 50, false) == 127 && by(100, -20, false) == 80, "absolut: derselbe Betrag fuer alle");
  o.lowest = 10; CHECK(by(20, -90, true) == 10 && by(5, 0, true) == 5, "tiefste Velocity einstellbar"); o.lowest = 1;

  // Festschreiben aendert in der eigenen Lane nichts am Klang
  for (int id = 1; id <= 3; ++id) {
    Pattern q = p;
    Apply(&q, 6, id, o);
    const Result a = Run(p, o), b = Run(q, o);
    bool same = true;
    for (int l = 0; l < kPads; ++l) for (int i = 0; i < 32; ++i) same = same && a.lane[l][i].out.vel == b.lane[l][i].out.vel;
    CHECK(same && q.rules[6].size() == static_cast<size_t>(3 - id), "APPLY klingt genau wie vorher");
  }
  { Pattern q = p; Options alone = o; alone.apply = 1; Apply(&q, 6, 2, alone); CHECK(q.rules[6].size() == 2 && q.rules[6][0].id == 1, "Option: nur diese Regel"); }
  { Pattern q = p; q.rules[6][0].mute = true; const Result x = Run(q, o); CHECK(Row(x, 10, 32) == ".............x...............x.." && x.lane[6][3].out.vel == 0, "MUTE: die Gaeste fehlen in beiden Lanes"); }
  { Pattern q = p; q.rules[6][0].off = true; CHECK(Run(q, o).lane[6][3].out.vel > 0, "BYPASS: sie sind wieder zu Hause"); }

  { Pattern q = p; const Pattern orig = p; Resize(&q, orig, 26, o); Resize(&q, orig, 64, o); CHECK(q.base[10][45].vel == 120 && q.base[10][61].vel == 120, "laenger: Inhalt wiederholt sich"); Resize(&q, orig, 32, o); CHECK(Write(q) == Write(orig), "zurueckziehen verliert nichts"); }
  { Pattern q; std::string text = Write(p), line; size_t a = 0, e; while ((e = text.find('\n', a)) != std::string::npos) { ReadLine(&q, text.substr(a, e - a)); a = e + 1; } CHECK(Write(q) == text, "Schreiben und Lesen heben sich auf"); }

  std::array<Pad, kPads> pads;
  const char* names[kPads] = {"Kick.wav", "Rimshot", "Snare Tight", "Clap", "Closed Hihat Short", ("\xc3\x9c" "berlanger Klangname"), "", "Ride_Cymbal", "Tom", "Tom", "Tom", "Tom", "Supercalifragilistic", "A", "B", "C"};
  for (int i = 0; i < kPads; ++i) { pads[i].name = names[i]; pads[i].exists = names[i][0] != 0; }
  const auto s = ShortNames(pads, 11);
  CHECK(s[0] == "Kick" && s[2] == "Snare Tight" && s[4] == "Cl HH Short" && s[5] == "\xc3\x9c" "berlanger" && s[6].empty() && s[7] == "Ride Cymbal" && s[12] == "Supercalifr", "Namen kuerzen");

  Document d;
  CHECK(!d.Load("Unsinn") && !d.Load("rules 1\nclip 0 32\n"), "Kaputtes wird abgelehnt");
  CHECK(d.Load("rules 1\nset lightHue 200\nclip 3 26\nnote 0 0 100 2500 0\nrule 0 4 0 3 1 0 -20 -1 0 0 1\nend\n"), "Gueltiges geladen");
  CHECK(d.Save() == "rules 1\nset lightHue 200\nclip 3 26\nnote 0 0 100 2500 0\nrule 0 4 0 3 1 0 -20 -1 0 0 1\nend\n", "und unveraendert gespeichert");
  Document clip;
  double t = 0;
  auto say = [&](const char* l) { clip.Receive(l, t); };
  say("H 1 x"); say("C 1 1 0 a"); say("L 1 8.0"); say("N 1 6 0 80 0.25"); say("E 1");
  clip.BeginEdit(); clip.PreviewSteps(26);
  CHECK(clip.LengthText() == "13/8" && clip.TakeOutgoing().empty(), "Laenge ziehen: gezeigt, aber nichts gesendet");
  clip.EndPreview(); clip.SetSteps(26); clip.EndEdit();
  CHECK(clip.TakeOutgoing() == std::vector<std::string>{"L 1 6.5"}, "beim Loslassen genau einmal gesendet");
  say("B 120"); double worst = 0;                       // 125 ms je Schritt, Meldungen bis zu 30 ms zu spaet
  for (int s = 0; s < 80; ++s) for (int k = 0; k < 5; ++k) { t = s * 125 + k * 25; if (k == (s * 7 % 3 ? 1 : 0)) say(("X " + std::to_string(s % 26)).c_str()); if (s > 30) { double e = clip.PlayPosition(t) - std::fmod(s + k / 5.0, 26); e -= 26 * std::round(e / 26); worst = std::max(worst, std::fabs(e)); } }
  CHECK(worst < .25, "Abspielposition laeuft fluessig trotz ungenauer Meldungen");
  for (const char* junk : {"", "N", "N x y z", "P 99 1 x", "P -1 1 x", "C", "S", "M 0 0", "O", "E 5", "N 0 0 0 1", "L 1"}) d.Receive(junk, 0);
  CHECK(d.where() == Document::Where::kOffline && d.BarSteps() == 16, "Unsinn auf der Leitung schadet nicht");
  return DONE();
}
