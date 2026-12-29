// Rules - das Fenster in der Flaeche, die Bitwig bereitstellt.
#pragma once
#include <cstdint>
#include <memory>

#include "ui/surface.h"

namespace rules {

class Window {
 public:
  virtual ~Window() = default;
  virtual bool SetParent(void* native_view) = 0;
  virtual void SetSize(uint32_t width, uint32_t height) = 0;
  virtual void Show(bool visible) = 0;
};

// done wird nach jeder Bedienung gerufen, damit Aenderungen sofort zu Bitwig gehen.
struct Done { void (*call)(void*); void* self; };
std::unique_ptr<Window> CreateRulesWindow(Surface* surface, Done done, uint32_t width, uint32_t height);
double WindowRoom();            // so hoch darf es auf dem Bildschirm werden, 0 = unbekannt
double Now();                   // ms, dieselbe Uhr wie im Dokument
const char* WindowApi();        // CLAP-Name der Fensterart, nullptr = hier gibt es keins

}  // namespace rules
