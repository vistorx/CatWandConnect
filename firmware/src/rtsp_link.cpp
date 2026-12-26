#include "rtsp_link.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>

namespace {

constexpr uint32_t kConnectMs = 3000;
constexpr uint32_t kSendMs = 3000;
constexpr uint32_t kWaitMs = 50;       // for packets, between two looks at the time and the phone
constexpr uint32_t kBusyMs = 10;       // of packets without a pause, before letting others run
constexpr int kMaxConnections = 5;     // for one image: a login, another transport
constexpr size_t kPacketBytes = 2048;  // UDP; an RTP packet fits in an Ethernet one

// The camera that needed UDP last time (a hash of its address), so a page
// coming back doesn't wait for TCP again.
std::atomic<uint32_t> udpCamera{0};

uint32_t hashOf(const camera::Target& target) {
  uint32_t hash = 2166136261u;
  for (char c : target.host + ":" + std::to_string(target.port)) hash = (hash ^ static_cast<uint8_t>(c)) * 16777619u;
  return hash ? hash : 1;
}

class Socket {
 public:
  Socket() = default;
  explicit Socket(int fd) : fd_(fd) {}
  Socket(Socket&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }
  Socket& operator=(Socket&& other) noexcept {
    std::swap(fd_, other.fd_);
    return *this;
  }
  Socket(const Socket&) = delete;
  Socket& operator=(const Socket&) = delete;
  ~Socket() {
    if (fd_ >= 0) close(fd_);
  }
  int fd() const { return fd_; }
  bool ok() const { return fd_ >= 0; }
  void nonBlocking() { fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL, 0) | O_NONBLOCK); }

 private:
  int fd_ = -1;
};

// Waits until one of `fds` is ready; false on timeout.
bool waitFor(const int* fds, int count, bool toWrite, uint32_t ms) {
  fd_set set;
  FD_ZERO(&set);
  int highest = -1;
  for (int i = 0; i < count; ++i) {
    if (fds[i] < 0) continue;
    FD_SET(fds[i], &set);
    highest = std::max(highest, fds[i]);
  }
  timeval timeout = {static_cast<decltype(timeval::tv_sec)>(ms / 1000),
                     static_cast<decltype(timeval::tv_usec)>(ms % 1000 * 1000)};
  return select(highest + 1, toWrite ? nullptr : &set, toWrite ? &set : nullptr, nullptr, &timeout) > 0;
}

Socket connectTo(const camera::Target& target, sockaddr_storage& peer) {
  addrinfo hints = {};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo* found = nullptr;
  if (getaddrinfo(target.host.c_str(), std::to_string(target.port).c_str(), &hints, &found) != 0 || !found) return Socket();
  std::unique_ptr<addrinfo, decltype(&freeaddrinfo)> keep(found, &freeaddrinfo);
  Socket s(socket(found->ai_family, SOCK_STREAM, 0));
  if (!s.ok()) return Socket();
  s.nonBlocking();
  if (connect(s.fd(), found->ai_addr, found->ai_addrlen) != 0) {
    if (errno != EINPROGRESS) return Socket();
    int fd = s.fd(), error = 0;
    socklen_t length = sizeof error;
    if (!waitFor(&fd, 1, true, kConnectMs) || getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length) != 0 || error != 0) {
      return Socket();
    }
  }
  int on = 1;
  setsockopt(s.fd(), IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
  std::memcpy(&peer, found->ai_addr, std::min<size_t>(found->ai_addrlen, sizeof peer));
  return s;
}

bool sendAll(const Socket& s, const std::string& text, RtspHost& host) {
  size_t sent = 0;
  const uint32_t start = host.now();
  while (sent < text.size()) {
    int n = send(s.fd(), text.data() + sent, text.size() - sent, 0);
    if (n > 0) {
      sent += static_cast<size_t>(n);
      continue;
    }
    if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) return false;
    if (host.now() - start > kSendMs) return false;
    int fd = s.fd();
    waitFor(&fd, 1, true, 100);
  }
  return true;
}

void setPort(sockaddr_storage& address, uint16_t port) {
  if (address.ss_family == AF_INET6) reinterpret_cast<sockaddr_in6&>(address).sin6_port = htons(port);
  else reinterpret_cast<sockaddr_in&>(address).sin_port = htons(port);
}

socklen_t lengthOf(const sockaddr_storage& address) {
  return address.ss_family == AF_INET6 ? sizeof(sockaddr_in6) : sizeof(sockaddr_in);
}

bool sameHost(const sockaddr_storage& a, const sockaddr_storage& b) {
  if (a.ss_family != b.ss_family) return false;
  if (a.ss_family == AF_INET6) {
    return std::memcmp(&reinterpret_cast<const sockaddr_in6&>(a).sin6_addr,
                       &reinterpret_cast<const sockaddr_in6&>(b).sin6_addr, sizeof(in6_addr)) == 0;
  }
  return reinterpret_cast<const sockaddr_in&>(a).sin_addr.s_addr == reinterpret_cast<const sockaddr_in&>(b).sin_addr.s_addr;
}

// An even port for RTP and the next one for RTCP, on the address the camera
// is reached from. 0 when none was free.
int openPair(const Socket& tcp, RtspHost& host, Socket& rtp, Socket& rtcp) {
  sockaddr_storage local = {};
  socklen_t length = sizeof local;
  if (getsockname(tcp.fd(), reinterpret_cast<sockaddr*>(&local), &length) != 0) return 0;
  for (int i = 0; i < 20; ++i) {
    const int port = 50000 + static_cast<int>(host.random() % 5000) * 2;
    Socket pair[2] = {Socket(socket(local.ss_family, SOCK_DGRAM, 0)), Socket(socket(local.ss_family, SOCK_DGRAM, 0))};
    bool ok = pair[0].ok() && pair[1].ok();
    for (int k = 0; ok && k < 2; ++k) {
      setPort(local, static_cast<uint16_t>(port + k));
      ok = bind(pair[k].fd(), reinterpret_cast<sockaddr*>(&local), lengthOf(local)) == 0;
    }
    if (!ok) continue;
    int size = 256 * 1024;  // key pictures come in bursts
    setsockopt(pair[0].fd(), SOL_SOCKET, SO_RCVBUF, &size, sizeof size);
    pair[0].nonBlocking();
    pair[1].nonBlocking();
    rtp = std::move(pair[0]);
    rtcp = std::move(pair[1]);
    return port;
  }
  return 0;
}

struct Memory {
  RtspHost& host;
  uint8_t* reader;
  uint8_t* picture;
  uint8_t* reorder = nullptr;  // from the first use of UDP on
  uint8_t* packet = nullptr;

  explicit Memory(RtspHost& h)
      : host(h), reader(static_cast<uint8_t*>(h.allocate(camera::RtspReader::kBufferBytes))),
        picture(static_cast<uint8_t*>(h.allocate(kRtspPictureBytes))) {}
  Memory(const Memory&) = delete;
  Memory& operator=(const Memory&) = delete;
  bool forUdp() {
    if (!reorder) reorder = static_cast<uint8_t*>(host.allocate(camera::ReorderBuffer::kBufferBytes));
    if (!packet) packet = static_cast<uint8_t*>(host.allocate(kPacketBytes));
    return reorder && packet;
  }
  ~Memory() {
    for (uint8_t* memory : {reader, picture, reorder, packet}) {
      if (memory) host.release(memory);
    }
  }
};

// One connection, from the first request to the last; returns once the
// client has ended or the phone went away.
void run(camera::RtspClient& client, const Socket& tcp, const Socket& rtp, const Socket& rtcp, sockaddr_storage peer,
         Memory& memory, RtspHost& host) {
  const int fds[] = {tcp.fd(), rtp.fd(), rtcp.fd()};
  uint32_t rested = host.now();
  client.start(rested);
  while (client.end() == camera::RtspClient::End::None && !host.cancelled()) {
    std::string out = client.takeOutgoing();
    if (!out.empty() && !sendAll(tcp, out, host)) {
      client.disconnected();
      return;
    }
    out = client.takeReport();
    if (!out.empty() && client.reportPort() > 0 && rtcp.ok()) {
      setPort(peer, static_cast<uint16_t>(client.reportPort()));
      sendto(rtcp.fd(), out.data(), out.size(), 0, reinterpret_cast<sockaddr*>(&peer), lengthOf(peer));
    }
    if (!waitFor(fds, 3, false, kWaitMs)) rested = host.now();
    if (host.now() - rested > kBusyMs) {
      host.rest();
      rested = host.now();
    }
    // UDP first, and all of it: the network keeps only a few packets for us.
    for (const Socket* s : {&rtp, &rtcp}) {
      for (int i = 0; s->ok() && i < 64; ++i) {
        sockaddr_storage from = {};
        socklen_t length = sizeof from;
        int n = recvfrom(s->fd(), memory.packet, kPacketBytes, 0, reinterpret_cast<sockaddr*>(&from), &length);
        if (n < 0) break;
        if (!sameHost(from, peer)) continue;  // only the camera
        if (s == &rtp) client.rtp(memory.packet, static_cast<size_t>(n), host.now());
        else client.rtcp(memory.packet, static_cast<size_t>(n));
      }
    }
    size_t room = 0;
    uint8_t* into = client.reader().room(room);
    int n = recv(tcp.fd(), into, room, 0);
    if (n > 0) {
      client.reader().commit(static_cast<size_t>(n));
      client.received(host.now());
    } else if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
      client.disconnected();
      return;
    }
    client.tick(host.now());
  }
}

std::string closingText(const camera::RtspClient& client, const char* reason, uint32_t ms) {
  return "closed after " + std::to_string(ms / 1000) + " s, " + std::to_string(client.bytes() / 1024) + " KB, " +
         std::to_string(client.pictures()) + " pictures, " + std::to_string(client.lost()) + " packets lost, " +
         std::to_string(client.dropped()) + " pictures skipped for a slow phone: " + reason;
}

}  // namespace

camera::RelayError showRtsp(const camera::Target& target, const std::string& user, const std::string& password,
                            RtspHost& host) {
  using camera::RelayError;
  using camera::RtspClient;
  using camera::StageLog;
  Memory memory(host);
  auto noMemory = [&host] {
    host.log(StageLog::Problem, "memory", "not enough memory for one more image");
    return RelayError::Busy;
  };
  auto refused = [&host] {
    host.log(StageLog::Problem, "login", "the camera hangs up on the login: taken as refused");
    return RelayError::Auth;
  };
  if (!memory.reader || !memory.picture) return noMemory();
  camera::Authenticator auth(user, password);
  bool reconnected = false;
  const uint32_t hash = hashOf(target);
  bool udp = udpCamera == hash;
  for (int i = 0; i < kMaxConnections && !host.cancelled(); ++i) {
    sockaddr_storage peer = {};
    Socket tcp = connectTo(target, peer);
    if (!tcp.ok()) {
      host.log(StageLog::Connection, "failed", "can't connect to the camera");
      return RelayError::Unreachable;
    }
    host.log(StageLog::Connection, "connected", "connected to the camera");
    Socket rtp, rtcp;
    RtspClient::Options options;
    options.target = target;
    options.user = user;
    options.password = password;
    options.udp = udp;
    options.self = host.random();
    options.nonce = [&host] {
      char text[17];
      snprintf(text, sizeof text, "%08x%08x", static_cast<unsigned>(host.random()), static_cast<unsigned>(host.random()));
      return std::string(text);
    };
    if (udp) {
      options.rtpPort = openPair(tcp, host, rtp, rtcp);
      if (!memory.forUdp() || options.rtpPort == 0) return noMemory();
    }
    RtspClient client(options, {memory.reader, memory.picture, kRtspPictureBytes, memory.reorder}, auth, host);
    const uint32_t start = host.now();
    run(client, tcp, rtp, rtcp, peer, memory, host);
    const std::string last = client.teardown();
    if (!last.empty()) {
      sendAll(tcp, last, host);
      int fd = tcp.fd();
      waitFor(&fd, 1, false, 200);  // some forget a TEARDOWN cut off by the end of the connection
    }
    if (client.begun()) {
      if (udp) udpCamera = hash;
      const char* reason = host.cancelled() ? "phone gone" : client.reason();
      host.log(StageLog::Close, reason, closingText(client, reason, host.now() - start));
      return RelayError::None;
    }
    if (host.cancelled()) return RelayError::None;
    switch (client.end()) {
      case RtspClient::End::UseUdp: udp = true; break;
      case RtspClient::End::Reconnect:
        // Once only: a camera that hangs up on the login again refuses it, and
        // may lock the account after a few more.
        if (reconnected) return refused();
        reconnected = true;
        break;
      default:
        if (udp && udpCamera == hash) udpCamera = 0;  // perhaps TCP again, next time
        if (client.error() != RelayError::None && client.error() != RelayError::Unreachable) return client.error();
        return reconnected && !auth.proven() ? refused() : RelayError::Unreachable;
    }
    auth = auth.fork();
  }
  return RelayError::Unreachable;
}
