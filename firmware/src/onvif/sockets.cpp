#include "sockets.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {

// How long a camera may stay silent in the middle of an answer.
constexpr uint32_t kSilenceMs = 3000;
// UDP gets lost: the probes go out again while the answers are awaited.
constexpr uint32_t kProbeAgainMs = 1200;

sockaddr_in socketAddress(uint32_t address, uint16_t port) {
  sockaddr_in out;
  memset(&out, 0, sizeof out);
  out.sin_family = AF_INET;
  out.sin_port = htons(port);
  out.sin_addr.s_addr = htonl(address);
  return out;
}

// Waits until `fd` can be read or written.
bool ready(int fd, bool write, uint32_t ms) {
  fd_set set;
  FD_ZERO(&set);
  FD_SET(fd, &set);
  timeval wait;
  wait.tv_sec = ms / 1000;
  wait.tv_usec = (ms % 1000) * 1000;
  return select(fd + 1, write ? nullptr : &set, write ? &set : nullptr, nullptr, &wait) > 0;
}

struct Closer {
  int fd;
  ~Closer() { close(fd); }
};

}  // namespace

uint32_t OnvifSockets::leftMs() const {
  const uint32_t spent = config_.nowMs() - startMs_;
  return spent >= config_.budgetMs ? 0 : config_.budgetMs - spent;
}

// A non-blocking socket that can only use the Wi-Fi; -1 when it can't be had.
int OnvifSockets::open(int type) const {
  int fd = socket(AF_INET, type, 0);
  if (fd < 0) return -1;
  sockaddr_in local = socketAddress(config_.home.address, 0);
  bool ok = bind(fd, reinterpret_cast<sockaddr*>(&local), sizeof local) == 0 && fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK) == 0;
  if (ok && !config_.interface.empty()) {
    ifreq device;
    memset(&device, 0, sizeof device);
    snprintf(device.ifr_name, sizeof device.ifr_name, "%s", config_.interface.c_str());
    ok = setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, &device, sizeof device) == 0;
  }
  if (ok) return fd;
  const int error = errno;
  close(fd);
  errno = error;
  return -1;
}

void OnvifSockets::probe(int fd, uint32_t to, onvif::SearchCount& count) {
  sockaddr_in address = socketAddress(to, onvif::kDiscoveryPort);
  for (const bool devices : {false, true}) {
    const uint32_t a = config_.random(), b = config_.random(), c = config_.random(), d = config_.random();
    char uuid[40];
    snprintf(uuid, sizeof uuid, "%08lx-%04x-4%03x-8%03x-%04x%08lx", static_cast<unsigned long>(a), unsigned(b >> 16), unsigned(b & 0xfff),
             unsigned(c >> 16 & 0xfff), unsigned(c & 0xffff), static_cast<unsigned long>(d));
    const std::string text = onvif::probeText(uuid, devices);
    if (sendto(fd, text.data(), text.size(), 0, reinterpret_cast<sockaddr*>(&address), sizeof address) == static_cast<ssize_t>(text.size())) {
      ++count.probes;
    } else {
      ++count.sendErrors;
      count.lastError = errno;
    }
  }
}

onvif::SearchCount OnvifSockets::discover(uint32_t to, uint32_t durationMs, std::vector<onvif::FoundCamera>& found) {
  onvif::SearchCount count;
  const bool group = to == onvif::kDiscoveryGroup;
  if (!group && !config_.home.has(to)) return count;
  int fd = open(SOCK_DGRAM);
  if (fd < 0) {
    ++count.sendErrors;
    count.lastError = errno;
    return count;
  }
  Closer closer{fd};
  if (group) {
    in_addr wifi;
    wifi.s_addr = htonl(config_.home.address);
    setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, &wifi, sizeof wifi);
  }
  const uint32_t start = config_.nowMs();
  uint32_t probedAt = start;
  probe(fd, to, count);
  for (;;) {
    const uint32_t now = config_.nowMs();
    if (now - start >= durationMs || outOfTime() || (!group && !found.empty())) return count;
    if (now - probedAt >= kProbeAgainMs) {
      probedAt = now;
      probe(fd, to, count);
    }
    if (!ready(fd, false, std::min<uint32_t>(100, durationMs - (now - start)))) continue;
    sockaddr_in from;
    socklen_t length = sizeof from;
    ssize_t size = recvfrom(fd, config_.buffer, config_.capacity, 0, reinterpret_cast<sockaddr*>(&from), &length);
    if (size <= 0) continue;
    const uint32_t sender = ntohl(from.sin_addr.s_addr);
    if (!config_.home.has(sender) || (!group && sender != to)) ++count.outside;
    else count.answered(onvif::addMatches(std::string_view(config_.buffer, size), sender, found));
  }
}

onvif::Failure OnvifSockets::exchange(const camera::Target& target, const std::string& request, bool headOnly, onvif::HttpResponse& response) {
  uint32_t host = 0;
  if (!onvif::parseIpv4(target.host, host) || !config_.home.has(host)) return onvif::Failure::NoConnection;
  if (outOfTime()) return onvif::Failure::OutOfTime;
  int fd = open(SOCK_STREAM);
  if (fd < 0) return onvif::Failure::NoConnection;
  Closer closer{fd};
  sockaddr_in address = socketAddress(host, target.port);
  if (connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof address) != 0) {
    int error = errno;
    if (error != EINPROGRESS || !ready(fd, true, std::min(connectMs_, leftMs()))) return onvif::Failure::NoConnection;
    socklen_t length = sizeof error;
    if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length) != 0 || error != 0) return onvif::Failure::NoConnection;
  }
  for (size_t sent = 0; sent < request.size();) {
    ssize_t n = send(fd, request.data() + sent, request.size() - sent, MSG_NOSIGNAL);
    if (n > 0) sent += n;
    else if ((errno != EAGAIN && errno != EWOULDBLOCK) || !ready(fd, true, std::min(kSilenceMs, leftMs()))) return onvif::Failure::NoAnswer;
  }
  onvif::ResponseReader reader(config_.buffer, config_.capacity, headOnly);
  char piece[512];
  bool any = false;
  for (;;) {
    if (!ready(fd, false, std::min(kSilenceMs, leftMs()))) break;
    ssize_t n = recv(fd, piece, sizeof piece, 0);
    if (n <= 0) break;
    any = true;
    if (reader.feed(piece, n)) break;
  }
  if (!reader.finish()) return outOfTime() ? onvif::Failure::OutOfTime : any ? onvif::Failure::NotHttp : onvif::Failure::NoAnswer;
  response = reader.response();
  return onvif::Failure::None;
}
