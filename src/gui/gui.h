// CLapi - das Fenster. Es zeigt ui/index.html und tauscht nur Texte mit dem
// Plugin aus; vom Abspielen weiss es nichts.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

namespace clapi {

struct GuiStatus {
  double position = 0;    // Sechzehntel
  int mode = 0;           // 0 steht, 1 DAW spielt, 2 Vorhoeren
  double tempo = 120;
  uint32_t notes = 0;
};

class GuiOwner {          // alle Aufrufe kommen im Hauptthread
 public:
  virtual ~GuiOwner() = default;
  virtual void OnGuiReady() = 0;
  virtual void OnGuiScore(const std::string& text) = 0;
  virtual void OnGuiState(const std::string& text) = 0;
  virtual void OnGuiPreview(bool on) = 0;
  virtual GuiStatus Status() = 0;
};

class Gui {
 public:
  virtual ~Gui() = default;
  virtual bool SetParent(void* native_view) = 0;
  virtual void SetSize(uint32_t width, uint32_t height) = 0;
  virtual void Show(bool visible) = 0;
  virtual void LoadState(const std::string& state) = 0;   // leer = Beispielprojekt behalten
};

extern const char kUiHtml[];
extern const unsigned long kUiHtmlSize;

std::unique_ptr<Gui> CreateGui(GuiOwner* owner, uint32_t width, uint32_t height);   // nullptr, wenn es hier kein Fenster gibt
const char* GuiApi();                                   // CLAP-Name der Fensterart, nullptr = keins

}  // namespace clapi
