#pragma once

// Remote access on the robot (CONTEXT.md, docs/adr/0015): the
// remote_access::RemoteAccess core with its providers (Tailscale, NetBird and WireGuard;
// the owner picks one), run on its own task, and its API
// (GET/PUT /api/remote-access, docs/api.md).
//
// Joining and leaving can take seconds (leaving waits for the client's
// tasks), so HTTP handlers never call the core: they check the request, leave
// it for the task, and answer from the status the task last published.

#include <ESPAsyncWebServer.h>
#include <auth/pin_guard.h>
#include <remote_access/remote_access.h>

#include <functional>
#include <mutex>
#include <string>

class RemoteAccessService {
 public:
  // `restart` restarts the robot soon: NetBird's client starts once per boot,
  // so a later change takes effect after a restart.
  void begin(AsyncWebServer& server, auth::PinGuard& pin, const String& hostname, std::function<void()> restart);

  // As last published by the task. Never carries the key.
  remote_access::Status status();

  // Whether `request` came from a device on the owner's private network
  // (100.64.0.0/10, or the NetBird or WireGuard network the robot is on): over remote
  // access, not from home.
  static bool viaRemoteAccess(AsyncWebServerRequest* request);

 private:
  static void taskEntry(void* self);
  void run();
  void getStatus(AsyncWebServerRequest* request);
  void putStatus(AsyncWebServerRequest* request, JsonVariant& body);

  static RemoteAccessService* active_;

  auth::PinGuard* pin_ = nullptr;
  std::string hostname_;
  std::function<void()> restart_;

  std::mutex lock_;  // guards everything below
  remote_access::Status published_;
  bool unsupported_ = false;  // no provider can run on this board: the task has ended
  // The owner's last change, for the task: kNone, or turn on (with a
  // provider, a key and its server) or off.
  enum class Change : uint8_t { None, On, Off };
  Change pending_ = Change::None;
  std::string pendingProvider_;
  std::string pendingKey_;
  std::string pendingServer_;
};