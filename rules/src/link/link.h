// Rules - die Leitung zur Extension: verbindet sich von selbst, immer wieder,
// nur innerhalb dieses Rechners. Ein eigener Thread wartet auf Zeilen und ruft
// dann wake(); gelesen und geschrieben wird vom Hauptthread aus.
#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace rules {

class Link {
 public:
  explicit Link(std::function<void()> wake);     // darf aus einem fremden Thread kommen
  ~Link();
  std::vector<std::string> TakeLines(bool* connected);
  void Send(const std::vector<std::string>& lines);

 private:
  void Loop();
  int Connect();
  bool Pause(int ms);

  std::function<void()> wake_;
  std::mutex mutex_;
  std::vector<std::string> in_;
  std::string out_;
  bool connected_ = false;
  std::atomic<bool> stop_{false};
  int pipe_[2] = {-1, -1};
  std::thread thread_;
};

}  // namespace rules
