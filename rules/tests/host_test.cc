// Laedt die fertige .clap-Datei wie eine DAW.
#include "check.h"
#include "mini_host.h"

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  MiniHost h;
  CHECK(h.Load(argv[1]), "geladen und gestartet");
  if (!h.plugin) return 1;
  h.plugin->activate(h.plugin, 48000, 32, 4096);
  h.plugin->start_processing(h.plugin);
  auto* ports = h.Ext<clap_plugin_note_ports_t>(CLAP_EXT_NOTE_PORTS);
  CHECK(ports && ports->count(h.plugin, true) == 1 && ports->count(h.plugin, false) == 1, "Noten rein, Noten raus");
  clap_event_note_t n{};
  n.header = {sizeof(n), 17, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_NOTE_ON, 0};
  n.key = 36; n.velocity = .7;
  const char* p = reinterpret_cast<const char*>(&n);
  h.in.emplace_back(p, p + sizeof(n));
  h.Process(0, true, 120, 256);
  CHECK(h.out.size() == 1 && h.out[0] == std::vector<char>(p, p + sizeof(n)), "Noten gehen unveraendert durch");
  const std::string state = "rules 1\nset windowWidth 1000\nclip 0 32\nnote 0 0 100 2500 0\nrule 0 1 0 3 1 0 -20 -1 0 0 0\nend\n";
  CHECK(h.Restore(state) && h.Save() == state, "Zustand geladen und wieder gespeichert");
  CHECK(!h.Restore("rules 1\nclip") && h.Save() == state, "Kaputter Zustand aendert nichts");
  h.plugin->on_main_thread(h.plugin);
  h.plugin->stop_processing(h.plugin);
  h.plugin->deactivate(h.plugin);
  h.plugin->destroy(h.plugin);
  CHECK(true, "beendet");
  return DONE();
}
