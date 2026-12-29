#include "ui/window.h"
namespace rules {
std::unique_ptr<Window> CreateRulesWindow(Surface*, Done, uint32_t, uint32_t) { return nullptr; }
double WindowRoom() { return 0; }
const char* WindowApi() { return nullptr; }
}  // namespace rules
