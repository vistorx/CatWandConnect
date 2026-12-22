#include "camera_relay.h"

#include <WiFi.h>
#include <camera/relay.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/stream_buffer.h>
#include <freertos/task.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <string>

#include "log.h"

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
// Internal RAM kept for the rest of the robot (web server, MQTT, Remote
// access): below it, one more image is refused as busy.
constexpr size_t kMinInternalFree = 40 * 1024;
// How long the web server's response waits for the camera's next bytes
// before trying again later (its next poll is up to half a second away).
// Short: the web server serves nobody else meanwhile.
constexpr uint32_t kFillWaitMs = 5;

camera::ViewerSlots slots(camera::kMaxViewers);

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
    if (!inner_) {
      start(request);
      return 0;
    }
    // On an ack the camera's next bytes are often about to come; on a poll the
    // camera is slow, don't wait.
    if (session_->phase == kStreaming && !somethingToSend(len > 0 ? kFillWaitMs : 0)) {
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

void relay(const std::shared_ptr<Session>& session) {
  camera::Target target;
  if (!camera::parseTarget(session->cam.address, target)) {
    fail(*session, camera::RelayError::NotRelayed);
    return;
  }
  WiFiClient client;
  if (!client.connect(target.host.c_str(), target.port, kConnectTimeoutMs)) {
    logProblem(-1, "camera unreachable");
    fail(*session, camera::RelayError::Unreachable);
    return;
  }
  {
    std::string request = camera::requestText(target, session->cam.user, session->cam.password);
    client.write(reinterpret_cast<const uint8_t*>(request.data()), request.size());
    std::fill(request.begin(), request.end(), '\0');  // it carries the login
  }
  std::string text;
  camera::ResponseHead head;
  if (!readHead(client, *session, text)) {
    client.stop();
    if (session->cancelled) return;
    logProblem(-2, "no answer from the camera");
    fail(*session, camera::RelayError::Unreachable);
    return;
  }
  camera::RelayError error = camera::parseResponseHead(text, head) ? camera::classify(head)
                                                                    : camera::RelayError::BadResponse;
  if (error != camera::RelayError::None) {
    client.stop();
    char what[64];
    snprintf(what, sizeof what, "camera answered %d (%s)", head.status, camera::relayErrorName(error));
    logProblem(head.status, what);
    fail(*session, error);
    return;
  }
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

void relayTask(void* arg) {
  auto* holder = static_cast<std::shared_ptr<Session>*>(arg);
  std::shared_ptr<Session> session = std::move(*holder);
  delete holder;
  relay(session);
  slots.release();
  session.reset();
  vTaskDelete(nullptr);
}

}  // namespace

bool CameraRelay::supported() { return heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0; }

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
  if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < kMinInternalFree || !slots.acquire()) {
    sendError(request, camera::RelayError::Busy);
    return;
  }
  auto session = std::make_shared<Session>();
  session->cam = cam;
  request->onDisconnect([session] { session->cancelled = true; });
  request->send(new RelayResponse(session));
  auto* holder = new std::shared_ptr<Session>(session);
  if (xTaskCreate(relayTask, "camera-relay", kTaskStackBytes, holder, 1, nullptr) != pdPASS) {
    delete holder;
    slots.release();
    fail(*session, camera::RelayError::Busy);
  }
}
