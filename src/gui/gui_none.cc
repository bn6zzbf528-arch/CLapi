// Systeme ohne Fenster (Linux-Tests): das Plugin spielt, zeigt aber nichts.
#include "gui/gui.h"
namespace clapi {
std::unique_ptr<Gui> CreateGui(GuiOwner*, uint32_t, uint32_t) { return nullptr; }
const char* GuiApi() { return nullptr; }
}  // namespace clapi
