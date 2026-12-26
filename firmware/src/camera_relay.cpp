#include "camera_relay.h"

#include <WiFi.h>
#include <camera/relay.h>
#include <camera/rtsp_client.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/stream_buffer.h>
#include <freertos/task.h>
#include <lwip/priv/tcp_priv.h>
#include <lwip/priv/tcpip_priv.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>

#include "log.h"
#include "rtsp_link.h"

namespace {

constexpr uint32_t kConnectTimeoutMs = 3000;
constexpr uint32_t kHeadTimeoutMs = 3000;
// No byte from the camera, or no room taken by the phone, for that long ends
// the relayed image (the page reconnects).
constexpr uint32_t kStallTimeoutMs = 10000;
constexpr size_t kMaxHeadBytes = 2048;
constexpr size_t kBufferBytes = 32 * 1024;  // per image, in PSRAM
constexpr size_t kReadBytes = 1436;
constexpr uint32_t kTaskStackBytes = 8192;
constexpr int kMaxRequests = 4;  // for one image: a login asked for, a nonce that expired
// RTSP: room for the largest picture and some more, per image, in PSRAM.
constexpr size_t kRtspBufferBytes = 768 * 1024;
constexpr uint32_t kRtspStackBytes = 10240;
// Above the main loop: over UDP, lwIP only keeps 6 packets for a task that
// doesn't come and take them. It waits for packets most of the time.
constexpr int kRtspPriority = 3;
// Internal RAM kept for the rest of the robot (web server, MQTT, Remote
// access): below it, one more image is refused as busy.
constexpr size_t kMinInternalFree = 40 * 1024;
// How long the web server's response waits for the camera's next bytes
// before trying again later (its next poll is up to half a second away).
// Short: the web server serves nobody else meanwhile.
constexpr uint32_t kFillWaitMs = 5;

camera::ViewerSlots slots(camera::kMaxViewers);

std::mutex refusedMutex;
camera::RefusedLogin refusedLogin;

// What the relay task found out about the camera's answer. The web server's
// task reads it; only the relay task writes it, before setting `phase`.
enum Phase : int { kWaiting, kStreaming, kFailed };

struct Session {
  camera::Camera cam;
  StreamBufferHandle_t buffer = nullptr;  // set before kStreaming
  std::string contentType;                // set before kStreaming
  camera::RelayError error = camera::RelayError::None;  // set before kFailed
  std::atomic<int> phase{kWaiting};
  std::atomic<bool> cancelled{false};  // the phone went away
  std::atomic<bool> finished{false};   // nothing more will come from the camera
  // The phone's connection, only to wake its response (see wake()).
  tcp_pcb* pcb = nullptr;
  void* pcbArgument = nullptr;
  std::atomic<bool> waking{false};

  ~Session() {
    if (buffer) vStreamBufferDeleteWithCaps(buffer);
  }
};

void sendError(AsyncWebServerRequest* request, camera::RelayError error) {
  char body[48];
  snprintf(body, sizeof body, "{\"error\":\"%s\"}", camera::relayErrorName(error));
  request->send(camera::relayErrorStatus(error), "application/json", body);
}

// One line per problem, not one per attempt: a page asks again every few
// seconds, every second for snapshots, and the log only keeps the last lines.
std::atomic<int> loggedStatus{0};  // of the last line below, 0 = the image was fine since

void logProblem(int status, const char* what) {
  if (loggedStatus.exchange(status) != status) logLine("[camera] relay: %s", what);
}

void fail(Session& session, camera::RelayError error) {
  session.error = error;
  session.phase = kFailed;
}

bool endsWithBlankLine(const std::string& head) {
  return head.size() >= 4 && head.compare(head.size() - 4, 4, "\r\n\r\n") == 0;
}

// Reads the camera's status line and headers; false on timeout or when the
// camera closed first.
bool readHead(WiFiClient& client, Session& session, std::string& head) {
  uint32_t start = millis();
  while (head.size() < kMaxHeadBytes && !endsWithBlankLine(head)) {
    if (session.cancelled) return false;
    int c = client.read();
    if (c >= 0) {
      head += static_cast<char>(c);
      continue;
    }
    if (!client.connected() || millis() - start > kHeadTimeoutMs) return false;
    vTaskDelay(pdMS_TO_TICKS(5));
  }
  return endsWithBlankLine(head);
}

// The phone's response. Everything here runs on the web server's task (its
// poll and ack events), never on the relay task: the relay task only fills
// the session's buffer and sets its phase. Until the camera has answered,
// the response sends nothing; then it hands over to a chunked response
// carrying the camera's Content-Type, or to the error.
//
// The chunked response takes one "in flight" credit on every call, even when
// it finds nothing to send, and only gets one back from each of the phone's
// acks. A call while the buffer is empty loses a credit for good, and after
// two the image freezes. So a call is passed on only when there is something
// to send, and the bytes of the acks held back go with the next one.
class RelayResponse : public AsyncWebServerResponse {
 public:
  explicit RelayResponse(std::shared_ptr<Session> session) : session_(std::move(session)) {}
  ~RelayResponse() override { delete inner_; }

  bool _sourceValid() const override { return true; }
  bool _finished() const override { return inner_ && inner_->_finished(); }
  bool _failed() const override { return inner_ && inner_->_failed(); }

  void _respond(AsyncWebServerRequest* request) override {
    _state = RESPONSE_HEADERS;
    start(request);
  }

  size_t _ack(AsyncWebServerRequest* request, size_t len, uint32_t time) override {
    session_->waking = false;  // before looking: what comes after this wakes it again
    if (!inner_) {
      start(request);
      return 0;
    }
    // On an ack the camera's next bytes are often about to come; on a poll the
    // camera is slow, don't wait. Nor for RTSP: wake() calls when they are there.
    if (session_->phase == kStreaming && !somethingToSend(len > 0 && !session_->pcb ? kFillWaitMs : 0)) {
      owed_ += len;
      return 0;
    }
    len += owed_;
    owed_ = 0;
    return inner_->_ack(request, len, time);
  }

 private:
  // Bytes, or the end of the image.
  bool somethingToSend(uint32_t waitMs) const {
    const uint32_t start = millis();
    while (!session_->finished && xStreamBufferIsEmpty(session_->buffer) == pdTRUE) {
      if (millis() - start >= waitMs) return false;
      vTaskDelay(1);
    }
    return true;
  }

  void start(AsyncWebServerRequest* request) {
    int phase = session_->phase;
    if (phase == kWaiting) return;
    if (phase == kFailed) {
      char body[48];
      snprintf(body, sizeof body, "{\"error\":\"%s\"}", camera::relayErrorName(session_->error));
      inner_ = request->beginResponse(camera::relayErrorStatus(session_->error), "application/json", body);
    } else {
      std::shared_ptr<Session> keep = session_;
      inner_ = request->beginChunkedResponse(
          session_->contentType.c_str(), [keep](uint8_t* out, size_t maxLen, size_t) -> size_t {
            const bool finished = keep->finished;  // read first: the last bytes come before it
            size_t n = xStreamBufferReceive(keep->buffer, out, maxLen, 0);
            return n > 0 || finished ? n : RESPONSE_TRY_AGAIN;  // 0: the end
          });
      inner_->addHeader("Cache-Control", "no-store");
    }
    inner_->_respond(request);
  }

  std::shared_ptr<Session> session_;
  AsyncWebServerResponse* inner_ = nullptr;
  size_t owed_ = 0;  // acknowledged bytes not passed on yet
};

#if CWC_CAMERA_RTSP

// Has the web server's task look at the buffer now. By itself it only does on
// the phone's acks and every half second: between two small H.264 pictures
// there is nothing left to acknowledge, and the image would come in jerks.
// This raises the connection's own half-second event early, holding lwIP's
// lock as lwIP does, and only while the connection is still there.
struct WakeCall {
  tcpip_api_call_data base;  // first: lwIP hands this back
  tcp_pcb* pcb;
  void* argument;
};

err_t raisePoll(tcpip_api_call_data* data) {
  const auto* call = reinterpret_cast<const WakeCall*>(data);
  for (tcp_pcb* pcb = tcp_active_pcbs; pcb; pcb = pcb->next) {
    if (pcb != call->pcb || pcb->callback_arg != call->argument) continue;
    if (pcb->poll) pcb->poll(pcb->callback_arg, pcb);
    break;
  }
  return ERR_OK;
}

void wake(Session& session) {
  if (!session.pcb || session.cancelled || session.waking.exchange(true)) return;
  WakeCall call = {};
  call.pcb = session.pcb;
  call.argument = session.pcbArgument;
  tcpip_api_call(raisePoll, &call.base);
}

#endif

// Copies the camera's body into the buffer until the camera is done, the
// phone went away, or either side stalls. Returns the bytes passed on.
size_t pump(WiFiClient& client, Session& session, const camera::ResponseHead& head) {
  uint8_t* in = static_cast<uint8_t*>(heap_caps_malloc(2 * kReadBytes, MALLOC_CAP_SPIRAM));
  if (!in) return 0;
  uint8_t* decoded = in + kReadBytes;
  camera::Dechunker dechunker;
  long left = head.chunked ? -1 : head.contentLength;
  size_t total = 0;
  uint32_t lastProgress = millis();
  while (!session.cancelled && left != 0 && !dechunker.done() && !dechunker.failed()) {
    int available = client.available();
    if (available <= 0) {
      if (!client.connected() || millis() - lastProgress > kStallTimeoutMs) break;
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }
    size_t want = std::min<size_t>(available, kReadBytes);
    if (left > 0) want = std::min<size_t>(want, static_cast<size_t>(left));
    int n = client.read(in, want);
    if (n <= 0) continue;
    if (left > 0) left -= n;
    const uint8_t* data = in;
    size_t length = n;
    if (head.chunked) {
      length = dechunker.feed(reinterpret_cast<const char*>(in), n, reinterpret_cast<char*>(decoded));
      data = decoded;
    }
    lastProgress = millis();
    size_t sent = 0;
    while (sent < length && !session.cancelled) {
      size_t now = xStreamBufferSend(session.buffer, data + sent, length - sent, pdMS_TO_TICKS(100));
      if (now > 0) lastProgress = millis();
      else if (millis() - lastProgress > kStallTimeoutMs) break;
      sent += now;
    }
    total += sent;
    if (sent < length) break;
  }
  heap_caps_free(in);
  return total;
}

std::string nonce() {
  char text[17];
  snprintf(text, sizeof text, "%08x%08x", unsigned(esp_random()), unsigned(esp_random()));
  return text;
}

// How the camera last asked to log in, so that a snapshot every second
// doesn't start with a refused request each time. In memory only.
class KnownLogin {
 public:
  camera::Authenticator get(const camera::Target& target, const camera::Camera& cam) {
    std::lock_guard<std::mutex> guard(mutex_);
    if (host_ == target.host && port_ == target.port && user_ == cam.user && password_ == cam.password) {
      return auth_.fork();
    }
    return camera::Authenticator(cam.user, cam.password);
  }
  void keep(const camera::Target& target, const camera::Camera& cam, const camera::Authenticator& auth) {
    if (cam.user.empty()) return;
    std::lock_guard<std::mutex> guard(mutex_);
    host_ = target.host;
    port_ = target.port;
    user_ = cam.user;
    password_ = cam.password;
    auth_ = auth;
  }

 private:
  std::mutex mutex_;
  std::string host_, user_, password_;
  uint16_t port_ = 0;
  camera::Authenticator auth_;
};
KnownLogin knownLogin;

// Connects, asks for the image and reads the head of the answer, a second
// time with the login if the camera wants one. False when the phone gets an
// error, or went away.
bool ask(WiFiClient& client, Session& session, const camera::Target& target, camera::ResponseHead& head) {
  camera::Authenticator auth = knownLogin.get(target, session.cam);
  for (int i = 0; i < kMaxRequests; ++i) {
    if (!client.connect(target.host.c_str(), target.port, kConnectTimeoutMs)) {
      logProblem(-1, "camera unreachable");
      fail(session, camera::RelayError::Unreachable);
      return false;
    }
    {
      std::string request = camera::requestText(target, auth.header("GET", target.path, nonce()));
      client.write(reinterpret_cast<const uint8_t*>(request.data()), request.size());
      std::fill(request.begin(), request.end(), '\0');  // it carries the login
    }
    std::string text;
    if (!readHead(client, session, text)) {
      client.stop();
      if (session.cancelled) return false;
      logProblem(-2, "no answer from the camera");
      fail(session, camera::RelayError::Unreachable);
      return false;
    }
    camera::RelayError error = camera::parseResponseHead(text, head) ? camera::classify(head)
                                                                      : camera::RelayError::BadResponse;
    if (error == camera::RelayError::None) {
      auth.accepted();
      knownLogin.keep(target, session.cam, auth);
      return true;
    }
    client.stop();
    // Some cameras refuse, or show a login page, without asking properly:
    // they get a Basic login once.
    const bool again = head.status == 401 ? auth.challenged(head.authenticate)
                                          : camera::mayWantLogin(head) &&
                                                auth.scheme() == camera::Authenticator::Scheme::None && auth.challenged({});
    if (again && i + 1 < kMaxRequests) continue;
    char what[80];
    snprintf(what, sizeof what, "camera answered %d (%s), login: %s", head.status, camera::relayErrorName(error),
             session.cam.user.empty() ? "none saved" : auth.schemeName());
    logProblem(head.status, what);
    fail(session, error);
    return false;
  }
  return false;
}

void relay(const std::shared_ptr<Session>& session, const camera::Target& target) {
  WiFiClient client;
  camera::ResponseHead head;
  if (!ask(client, *session, target, head)) return;
  session->buffer = xStreamBufferCreateWithCaps(kBufferBytes, 1, MALLOC_CAP_SPIRAM);
  if (!session->buffer) {
    client.stop();
    fail(*session, camera::RelayError::Busy);
    return;
  }
  session->contentType = head.contentType;
  session->phase = kStreaming;
  loggedStatus = 0;
  uint32_t start = millis();
  size_t total = pump(client, *session, head);
  client.stop();
  session->finished = true;
  if (session->cam.mode == camera::Mode::Snapshot) return;
  logLine("[camera] relay closed after %u s, %u KB, %s", unsigned((millis() - start) / 1000), unsigned(total / 1024),
          session->cancelled ? "phone gone" : "camera done");
}

// --- RTSP ---------------------------------------------------------------------

#if CWC_CAMERA_RTSP

// What was already logged, for every image: the page tries again and again.
std::mutex stageMutex;
camera::StageLog stages;
std::string stagesAddress;

// Puts the client's pictures into the session's buffer, whole or not at all.
class RtspViewer : public RtspHost {
 public:
  explicit RtspViewer(Session& session) : session_(session) {}

  bool begin(const std::string& contentType) override {
    session_.buffer = xStreamBufferCreateWithCaps(kRtspBufferBytes, 1, MALLOC_CAP_SPIRAM);
    if (!session_.buffer) return false;
    session_.contentType = contentType;
    session_.phase = kStreaming;
    return true;
  }
  bool admit(size_t n, bool key) override {
    return gate_.admit(n, key, xStreamBufferBytesAvailable(session_.buffer),
                       xStreamBufferSpacesAvailable(session_.buffer), millis());
  }
  void write(const std::string& head, const uint8_t* data, size_t n) override {
    // There is room: admit() just said so, and only this task writes.
    xStreamBufferSend(session_.buffer, head.data(), head.size(), 0);
    xStreamBufferSend(session_.buffer, data, n, 0);
    wake(session_);
  }
  void log(camera::StageLog::Stage stage, const std::string& key, const std::string& text) override {
    unsigned skipped = 0;
    {
      std::lock_guard<std::mutex> guard(stageMutex);
      if (stagesAddress != session_.cam.address) {
        stagesAddress = session_.cam.address;
        stages.clear();
      }
      if (!stages.fresh(stage, key, millis(), skipped)) return;
    }
    char more[48] = "";
    if (skipped > 0) snprintf(more, sizeof more, " (and %u times before)", skipped);
    logLine("[camera] RTSP: %s%s", text.c_str(), more);
    // Tight on some boards: worth knowing from a report.
    if (stage == camera::StageLog::Close) {
      logLine("[camera] RTSP: %u bytes of stack and %u KB of internal memory were left",
              unsigned(uxTaskGetStackHighWaterMark(nullptr)), unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
    }
  }
  bool cancelled() override { return session_.cancelled; }
  uint32_t now() override { return millis(); }
  uint32_t random() override { return esp_random(); }
  void rest() override { vTaskDelay(1); }
  void* allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }
  void release(void* memory) override { heap_caps_free(memory); }

 private:
  Session& session_;
  camera::PictureGate gate_;
};

void relayRtsp(Session& session, const camera::Target& target) {
  RtspViewer viewer(session);
  camera::RelayError error = showRtsp(target, session.cam.user, session.cam.password, viewer);
  if (session.phase == kStreaming) session.finished = true;
  else fail(session, error == camera::RelayError::None ? camera::RelayError::Unreachable : error);
  wake(session);
}

#endif

// Its own function: vTaskDelete() never returns, so nothing in the task's own
// body is ever freed.
void showImage(const std::shared_ptr<Session>& session) {
  const camera::Camera& cam = session->cam;
  camera::Target target;
  if (!camera::parseTarget(cam.address, target)) {
    fail(*session, camera::RelayError::NotRelayed);
  } else if (!target.rtsp) {
    relay(session, target);
  } else {
#if CWC_CAMERA_RTSP
    relayRtsp(*session, target);
#else
    fail(*session, camera::RelayError::NotRelayed);
#endif
  }
  if (session->phase == kFailed && session->error == camera::RelayError::Auth && cam.hasCredentials()) {
    std::lock_guard<std::mutex> guard(refusedMutex);
    refusedLogin.refused(cam.address, cam.user, cam.password, millis());
  }
}

void relayTask(void* arg) {
  auto* holder = static_cast<std::shared_ptr<Session>*>(arg);
  std::shared_ptr<Session> session = std::move(*holder);
  delete holder;
  showImage(session);
  slots.release();
  session.reset();
  vTaskDelete(nullptr);
}

}  // namespace

bool CameraRelay::supported() { return heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0; }

bool CameraRelay::rtspSupported() { return CWC_CAMERA_RTSP && supported(); }

void CameraRelay::cameraSaved() {
  std::lock_guard<std::mutex> guard(refusedMutex);
  refusedLogin.forget();
}

void CameraRelay::begin(AsyncWebServer& server, std::function<camera::Camera()> camera) {
  camera_ = std::move(camera);
  server.on("/api/camera/stream", HTTP_GET, [this](AsyncWebServerRequest* request) { handle(request); });
}

void CameraRelay::handle(AsyncWebServerRequest* request) {
  camera::Camera cam = camera_();
  if (!camera::relayed(cam, supported())) {
    sendError(request, camera::RelayError::NotRelayed);
    return;
  }
  {
    std::lock_guard<std::mutex> guard(refusedMutex);
    if (refusedLogin.holds(cam.address, cam.user, cam.password, millis())) {
      sendError(request, camera::RelayError::Auth);
      return;
    }
  }
  if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < kMinInternalFree || !slots.acquire()) {
    sendError(request, camera::RelayError::Busy);
    return;
  }
  auto session = std::make_shared<Session>();
  session->cam = cam;
  request->onDisconnect([session] { session->cancelled = true; });
  request->send(new RelayResponse(session));
  auto* holder = new std::shared_ptr<Session>(session);
  const bool rtsp = camera::isRtsp(cam.address);
  if (rtsp) {
    request->client()->setNoDelay(true);
    session->pcb = request->client()->pcb();
    if (session->pcb) session->pcbArgument = session->pcb->callback_arg;
  }
  if (xTaskCreate(relayTask, "camera-relay", rtsp ? kRtspStackBytes : kTaskStackBytes, holder, rtsp ? kRtspPriority : 1,
                  nullptr) != pdPASS) {
    delete holder;
    slots.release();
    fail(*session, camera::RelayError::Busy);
  }
}
