// Das Plugin ohne DAW und Fenster: Dokument und Leitung, gesteuert ueber Textzeilen (fuer verbund_test.py).
#include <chrono>
#include <iostream>
#include <mutex>
#include <sstream>
#include <thread>

#include "core/document.h"
#include "link/link.h"

using namespace rules;
static double Now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

int main() {
  Document doc;
  std::mutex m;
  std::vector<std::string> commands;
  bool end = false;
  std::thread reader([&] { for (std::string l; std::getline(std::cin, l);) { std::lock_guard<std::mutex> g(m); commands.push_back(l); } std::lock_guard<std::mutex> g(m); end = true; });
  std::string saved;
  {
    Link link([] {});
    while (true) {
      std::vector<std::string> todo;
      { std::lock_guard<std::mutex> g(m); todo.swap(commands); if (end && todo.empty()) break; }
      bool on = false;
      const auto lines = link.TakeLines(&on);
      if (!on) doc.Connected(false);
      for (auto& l : lines) doc.Receive(l, Now());
      doc.Tick(Now());
      for (auto& l : todo) {
        std::istringstream in(l);
        std::string c;
        in >> c;
        if (c == "set") { int p, x, v; in >> p >> x >> v; doc.BeginEdit(); doc.SetNote(p, x, v); doc.EndEdit(); }
        else if (c == "steps") { int n; in >> n; doc.BeginEdit(); doc.SetSteps(n); doc.EndEdit(); }
        else if (c == "rule") { int p; Rule r; in >> p >> r.steps >> r.every >> r.start >> r.amount >> r.target; doc.BeginEdit(); doc.AddRule(p, r); doc.EndEdit(); }
        else if (c == "apply") { int p, id; in >> p >> id; doc.BeginEdit(); doc.ApplyRule(p, id); doc.EndEdit(); }
        else if (c == "undo") doc.Undo();
        else if (c == "create") doc.CreateClip();
        else if (c == "own") { std::string t; std::getline(in, t); doc.SetOwnTrack(t.empty() ? t : t.substr(1)); }
        else if (c == "save") { saved = doc.Save(); std::cout << "SAVED " << saved.size() << std::endl; }
        else if (c == "load") { std::cout << "LOADED " << doc.Load(saved) << std::endl; }
        else if (c == "state") {
          std::cout << "STATE " << static_cast<int>(doc.where()) << " " << doc.pattern().steps << " " << doc.meter_num() << "/" << doc.meter_den() << " " << static_cast<int>(doc.PlayPosition(Now())) << " |";
          for (auto& p : doc.pads()) std::cout << (p.exists ? p.label : "-") << "|";
          std::cout << std::endl;
        } else if (c == "out" || c == "base") {
          std::cout << "DUMP " << doc.pattern().steps / 4.0;
          for (int p = 0; p < kPads; ++p) for (int i = 0; i < doc.pattern().steps; ++i) { const int v = c == "out" ? doc.result().lane[p][i].out.vel : doc.pattern().base[p][i].vel; if (v) std::cout << " " << p << ":" << i << ":" << v; }
          std::cout << std::endl;
        } else if (c == "look") { std::string k; in >> k; std::cout << "LOOK " << doc.Look(k, -1) << std::endl; }
        else if (c == "rules") { int n = 0; for (auto& r : doc.pattern().rules) n += static_cast<int>(r.size()); std::cout << "RULES " << n << std::endl; }
      }
      link.Send(doc.TakeOutgoing());
      std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
  }
  reader.join();
}
