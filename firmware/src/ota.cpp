#include "ota.h"

#include <Update.h>

#include "pin_http.h"
#include "log.h"
#include "remote_access/service.h"

namespace {

// ESP image header: magic byte, then the target chip id at offset 12.
constexpr uint8_t kImageMagic = 0xE9;
constexpr size_t kChipIdOffset = 12;

// The web server drops a client silent for 3 s. On a weak Wi-Fi a few packets
// lost in a row stall an upload for longer than that: let it catch up.
constexpr uint32_t kUploadTimeoutS = 20;

// An upload silent for this long gives way to a new one: its sender probably
// lost the connection and is trying again.
constexpr uint32_t kStalledMs = 3000;

uint16_t chipId(cwc::Chip chip) {
  switch (chip) {
    case cwc::Chip::Esp32S3: return 0x0009;
    case cwc::Chip::Esp32C3: return 0x0005;
    case cwc::Chip::Esp32: break;
  }
  return 0x0000;
}

// One upload at a time; the network task runs every handler, so no locking.
struct Upload {
  const AsyncWebServerRequest* request = nullptr;  // the one it belongs to
  bool active = false;                             // the firmware is being written
  bool done = false;                               // written, verified and bootable
  uint32_t lastChunkMs = 0;                        // when its last bytes came
  const char* error = nullptr;                     // set when the upload is refused or fails
};
Upload upload;

// The connection is gone: what it was sending, if unfinished, is dropped.
void forgetUpload(const AsyncWebServerRequest* request) {
  if (upload.request != request) return;
  if (upload.active) {
    Update.abort();
    logLine("[update] interrupted");
  }
  upload = Upload{};
}

std::string bearer(AsyncWebServerRequest* request) {
  if (!request->hasHeader("Authorization")) return "";
  String value = request->header("Authorization");
  return value.startsWith("Bearer ") ? value.substring(7).c_str() : "";
}

// The page's second confirmation for an update over remote access.
bool remoteConfirmed(AsyncWebServerRequest* request) {
  return request->hasHeader("X-Remote-Confirm") && request->header("X-Remote-Confirm") == "1";
}

// Why an upload starting with these bytes is refused, or null.
const char* refusal(AsyncWebServerRequest* request, auth::PinGuard& pin, cwc::Chip chip, const uint8_t* data,
                    size_t len) {
  if (!pin.authorized(bearer(request), millis())) return "pin_required";
  // Far from the robot, nobody may be there to power it back if the update
  // goes wrong: the page asks a second time (docs/api.md).
  if (RemoteAccessService::viaRemoteAccess(request) && !remoteConfirmed(request)) return "remote_confirm_required";
  if (len <= kChipIdOffset + 1 || data[0] != kImageMagic) return "not_firmware";
  if ((data[kChipIdOffset] | data[kChipIdOffset + 1] << 8) != chipId(chip)) return "wrong_chip";
  return nullptr;
}

}  // namespace

void registerOta(AsyncWebServer& server, auth::PinGuard& pin, cwc::Chip chip, std::function<void()> onStart,
                 std::function<void()> onChunk, std::function<void()> onDone) {
  server.on(
      // Exact: /api/update/available is another route (device_api.cpp).
      AsyncURIMatcher::exact("/api/update"), HTTP_POST,
      // Runs once the whole body has been received.
      [onDone](AsyncWebServerRequest* request) {
        // Nothing of this request's was kept: it had no file, or another
        // update was running.
        const bool own = upload.request == request;
        const bool done = own && upload.done;
        const char* error = own ? upload.error : upload.request != nullptr ? "update_failed" : "not_firmware";
        if (own) forgetUpload(request);
        if (done) {
          request->send(200, "application/json", "{\"ok\":true,\"restart\":true}");
          onDone();
          return;
        }
        int code = 400;
        if (error != nullptr && strcmp(error, "pin_required") == 0) code = 401;
        if (error != nullptr && strcmp(error, "remote_confirm_required") == 0) code = 428;
        String body = String("{\"error\":\"") + (error ? error : "update_failed") + "\",\"detail\":\"" +
                      Update.errorString() + "\"}";
        request->send(code, "application/json", body);
      },
      // Runs for each chunk of the uploaded file.
      [&pin, chip, onStart, onChunk](AsyncWebServerRequest* request, const String&, size_t index, uint8_t* data, size_t len,
                            bool final) {
        if (index == 0) {
          const char* refused = refusal(request, pin, chip, data, len);
          if (upload.request != nullptr && upload.request != request) {
            const bool stalled = !upload.done && millis() - upload.lastChunkMs >= kStalledMs;
            if (refused != nullptr || !stalled) return;
          }
          forgetUpload(upload.request);
          upload.request = request;
          request->onDisconnect([request] { forgetUpload(request); });
          if (refused != nullptr) {
            upload.error = refused;
          } else if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
            upload.error = "update_failed";
          } else {
            upload.active = true;
            request->client()->setRxTimeout(kUploadTimeoutS);
            logLine("[update] receiving firmware");
            onStart();
          }
        }
        if (upload.request != request || !upload.active) return;
        upload.lastChunkMs = millis();
        onChunk();

        if (Update.write(data, len) != len) {
          upload.error = "update_failed";
          Update.abort();
          upload.active = false;
          return;
        }
        if (final) {
          // Verifies the image and only then marks the new slot bootable.
          upload.done = Update.end(true);
          if (!upload.done) upload.error = "update_failed";
          upload.active = false;
          logLine("[update] %s (%u bytes)", upload.error ? "failed" : "done", unsigned(index + len));
        }
      });
}
