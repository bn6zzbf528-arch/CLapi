// Rules - der Rechenkern: Noten, Regeln und was daraus klingt. Kennt weder
// Bitwig noch ein Fenster und ist darum vollstaendig testbar.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace rules {

constexpr int kPads = 16;         // Pad 0 liegt unten (Kick)
constexpr int kMaxSteps = 192;    // 8 Takte 6/4 in Sechzehnteln
constexpr int kMaxRules = 5;

struct Note {
  int vel = 0;                    // 1..127, 0 = keine Note
  float dur = .25f;               // in Vierteln
  bool settled = false;           // war einmal Gast und wurde festgeschrieben
};

struct Rule {
  enum class Act { kVelocity, kMute };
  int id = 0;
  bool steps = false;             // zaehlt Schritte statt Noten
  int every = 3, start = 1;
  Act act = Act::kVelocity;
  int amount = 0;                 // -100..100 Prozent
  int target = -1;                // Pad, zu dem verschoben wird; -1 = bleibt
  bool off = false;               // Bypass
  bool mute = false;              // Gaeste bleiben stumm und gehen nicht zurueck
};

// Zum Ausprobieren in Bitwig einstellbar. 0 ist immer das zuerst Verabredete.
struct Options {
  int velocity = 0;               // 0 relativ (Prozent vom Wert), 1 absolut (gleicher Betrag fuer alle)
  int lowest = 1;
  int seat = 0;                   // besetzter Platz: 0 lauter gewinnt, 1 Gast, 2 eigene
  int apply = 0;                  // 0 mit den Regeln darueber, 1 allein
  int settled = 0;                // festgeschriebene Gaeste: 0 zaehlen mit, 1 nicht
  int changed = 0;                // nur veraenderte Noten: 0 zaehlen weiter, 1 sind vergeben
  int targets = 0;                // Move bietet 0 belegte Pads, 1 alle
  int grow = 0;                   // laenger werden: 0 wiederholen, 1 leer
};

using Lanes = std::array<std::vector<Note>, kPads>;

struct Pattern {
  int steps = 32;
  Lanes base;                     // was dem Pattern gehoert (weiss)
  std::array<std::vector<Rule>, kPads> rules;
  Pattern() { for (auto& l : base) l.resize(kMaxSteps); }
};

struct Guest { int rule; int vel; float dur; };

struct Cell {
  Note own;                       // vel 0 = leer oder weggenommen
  int ghost = 0;                  // Velocity der Note, die hier fehlt
  std::vector<int> touched;       // Regeln, die diese eigene Note ausgewaehlt haben
  std::vector<Guest> guests;      // alle, auch die nicht hoerbaren
  int heard = -1;                 // Index in guests oder -1: die eigene klingt
  Note out;                       // was klingt
};

struct Result { std::array<std::vector<Cell>, kPads> lane; };

int ChangeVelocity(int vel, int amount, const Options& o);
Result Run(const Pattern& p, const Options& o);
// Schreibt eine Regel fest (je nach Option mit denen darueber); sie verschwindet danach.
void Apply(Pattern* p, int pad, int rule_id, const Options& o);
void Resize(Pattern* p, const Pattern& original, int steps, const Options& o);

std::string Write(const Pattern& p);                    // Zeilen, ohne Kopf
bool ReadLine(Pattern* p, const std::string& line);     // false = gehoert nicht dazu

}  // namespace rules
