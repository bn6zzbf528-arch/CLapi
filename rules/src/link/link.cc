#include "link/link.h"

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace rules {
namespace {
constexpr int kFirstPort = 48753, kPorts = 5, kBeat = 40;     // ms zwischen zwei Weckrufen
#ifdef MSG_NOSIGNAL
constexpr int kSendFlags = MSG_NOSIGNAL;
#else
constexpr int kSendFlags = 0;                                 // Mac: SO_NOSIGPIPE unten
#endif
void Unblock(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK); fcntl(fd, F_SETFD, FD_CLOEXEC); }
}  // namespace

Link::Link(std::function<void()> wake) : wake_(std::move(wake)) {
  if (pipe(pipe_) == 0) { Unblock(pipe_[0]); Unblock(pipe_[1]); }
  thread_ = std::thread([this] { Loop(); });
}

Link::~Link() {
  stop_ = true;
  if (write(pipe_[1], "x", 1) < 0) { /* der Thread wacht auch von allein auf */ }
  thread_.join();
  close(pipe_[0]);
  close(pipe_[1]);
}

std::vector<std::string> Link::TakeLines(bool* connected) {
  std::lock_guard<std::mutex> l(mutex_);
  *connected = connected_;
  std::vector<std::string> v;
  v.swap(in_);
  return v;
}

void Link::Send(const std::vector<std::string>& lines) {
  if (lines.empty()) return;
  {
    std::lock_guard<std::mutex> l(mutex_);
    if (!connected_) return;
    for (auto& s : lines) { out_ += s; out_ += '\n'; }
  }
  if (write(pipe_[1], "x", 1) < 0) { /* Pipe voll = Thread ist ohnehin wach */ }
}

bool Link::Pause(int ms) {
  pollfd p{pipe_[0], POLLIN, 0};
  poll(&p, 1, ms);
  char b[64];
  while (read(pipe_[0], b, sizeof(b)) > 0) {}
  return !stop_;
}

// Sucht die Extension auf ihren moeglichen Anschluessen; sie gruesst mit "H 1".
int Link::Connect() {
  for (int i = 0; i < kPorts && !stop_; ++i) {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    Unblock(fd);
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
#ifdef SO_NOSIGPIPE
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<uint16_t>(kFirstPort + i));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    pollfd p{fd, POLLOUT, 0};
    int err = 0;
    socklen_t n = sizeof(err);
    if ((connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == 0 || errno == EINPROGRESS) && poll(&p, 1, 300) == 1 &&
        getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &n) == 0 && err == 0) {
      p.events = POLLIN;
      char hello[4] = {};
      if (poll(&p, 1, 1000) == 1 && recv(fd, hello, 4, MSG_PEEK) == 4 && !std::memcmp(hello, "H 1 ", 4)) return fd;
    }
    close(fd);
  }
  return -1;
}

void Link::Loop() {
  while (!stop_) {
    const int fd = Connect();
    if (fd < 0) { if (!Pause(1000)) break; continue; }
    { std::lock_guard<std::mutex> l(mutex_); connected_ = true; in_.clear(); out_.clear(); }
    std::string partial, sending;
    auto last = std::chrono::steady_clock::now();
    bool alive = true;
    while (alive && !stop_) {
      { std::lock_guard<std::mutex> l(mutex_); sending += out_; out_.clear(); }
      while (!sending.empty()) {
        const ssize_t n = send(fd, sending.data(), sending.size(), kSendFlags);
        if (n > 0) sending.erase(0, static_cast<size_t>(n));
        else { if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) alive = false; break; }
      }
      pollfd p[2] = {{fd, static_cast<short>(POLLIN | (sending.empty() ? 0 : POLLOUT)), 0}, {pipe_[0], POLLIN, 0}};
      poll(p, 2, kBeat);
      char b[8192];
      while (read(pipe_[0], b, sizeof(b)) > 0) {}
      bool news = false;
      for (;;) {
        const ssize_t n = recv(fd, b, sizeof(b), 0);
        if (n > 0) { partial.append(b, static_cast<size_t>(n)); continue; }
        if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) alive = false;
        break;
      }
      size_t from = 0;
      {
        std::lock_guard<std::mutex> l(mutex_);
        for (size_t e; (e = partial.find('\n', from)) != std::string::npos; from = e + 1) { in_.push_back(partial.substr(from, e - from)); news = true; }
      }
      partial.erase(0, from);
      const auto now = std::chrono::steady_clock::now();
      if (news || now - last > std::chrono::milliseconds(kBeat)) { last = now; wake_(); }
    }
    close(fd);
    { std::lock_guard<std::mutex> l(mutex_); connected_ = false; }
    if (!stop_) { wake_(); Pause(300); }
  }
}

}  // namespace rules
