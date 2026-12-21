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
constexpr uint32_t kTaskStackBytes = 6144;
// Internal RAM kept for the rest of the robot (web server, MQTT, Remote
// access): below it, one more image is refused as busy.
constexpr size_t kMinInternalFree = 40 * 1024;
// How long the web server's response waits for the camera's next bytes
// before trying again later (its next poll is up to half a second away).
constexpr TickType_t kFillWait = pdMS_TO_TICKS(20);

camera::ViewerSlots slots(camera::kMaxViewers);

struct Session {
  AsyncWebServerRequestPtr request;
  camera::Camera cam;
  StreamBufferHandle_t buffer = nullptr;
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

void sendError(Session& session, camera::RelayError error) {
  if (auto request = session.request.lock()) sendError(request.get(), error);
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

// Hands the camera's answer to the phone: a chunked response that drains the
// session's buffer, from the web server's task.
bool startResponse(const std::shared_ptr<Session>& session, const std::string& contentType) {
  auto request = session->request.lock();
  if (!request) return false;
  std::shared_ptr<Session> keep = session;
  AsyncWebServerResponse* response = request->beginChunkedResponse(
      contentType.c_str(), [keep](uint8_t* out, size_t maxLen, size_t) -> size_t {
        size_t n = xStreamBufferReceive(keep->buffer, out, maxLen, 0);
        if (n > 0) return n;
        if (keep->finished) return xStreamBufferReceive(keep->buffer, out, maxLen, 0);  // 0: the end
        n = xStreamBufferReceive(keep->buffer, out, maxLen, kFillWait);
        return n > 0 ? n : RESPONSE_TRY_AGAIN;
      });
  response->addHeader("Cache-Control", "no-store");
  request->send(response);
  return true;
}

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
    sendError(*session, camera::RelayError::NotRelayed);
    return;
  }
  WiFiClient client;
  if (!client.connect(target.host.c_str(), target.port, kConnectTimeoutMs)) {
    logLine("[camera] relay: camera unreachable");
    sendError(*session, camera::RelayError::Unreachable);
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
    logLine("[camera] relay: no answer from the camera");
    sendError(*session, camera::RelayError::Unreachable);
    return;
  }
  camera::RelayError error = camera::parseResponseHead(text, head) ? camera::classify(head)
                                                                    : camera::RelayError::BadResponse;
  if (error != camera::RelayError::None) {
    client.stop();
    logLine("[camera] relay: camera answered %d (%s)", head.status, camera::relayErrorName(error));
    sendError(*session, error);
    return;
  }
  session->buffer = xStreamBufferCreateWithCaps(kBufferBytes, 1, MALLOC_CAP_SPIRAM);
  if (!session->buffer) {
    client.stop();
    sendError(*session, camera::RelayError::Busy);
    return;
  }
  if (!startResponse(session, head.contentType)) {
    client.stop();
    return;
  }
  uint32_t start = millis();
  size_t total = pump(client, *session, head);
  client.stop();
  session->finished = true;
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
  session->request = request->pause();
  auto* holder = new std::shared_ptr<Session>(session);
  if (xTaskCreate(relayTask, "camera-relay", kTaskStackBytes, holder, 1, nullptr) != pdPASS) {
    delete holder;
    slots.release();
    sendError(request, camera::RelayError::Busy);
  }
}
