#include <remote_access/remote_access.h>
#include <unity.h>

#include <algorithm>
#include <string>
#include <vector>

#include "../fakes.h"

using namespace remote_access;

namespace {

// A provider client that records what it is asked and reports what the test sets.
class FakeProvider : public Provider {
 public:
  explicit FakeProvider(const char* name = "tailscale", bool hasRoutes = true, bool once = false)
      : name_(name), routes_(hasRoutes), once_(once) {}
  const char* id() const override { return name_; }
  bool available() const override { return isAvailable; }
  bool routes() const override { return routes_; }
  bool startsOncePerBoot() const override { return once_; }
  bool start(const std::string& key, const std::string& deviceName, const std::string& server) override {
    calls.push_back("start " + key + " as " + deviceName + (server.empty() ? "" : " at " + server));
    running = startWorks;
    return startWorks;
  }
  void stop() override {
    calls.push_back("stop");
    running = false;
  }
  void forget() override { calls.push_back("forget"); }
  void networkChanged() override { calls.push_back("networkChanged"); }
  void tick() override { ++ticks; }
  ProviderStatus status() const override { return reported; }

  bool isAvailable = true;
  bool startWorks = true;
  bool running = false;
  int ticks = 0;
  ProviderStatus reported;
  std::vector<std::string> calls;

 private:
  const char* name_;
  bool routes_;
  bool once_;
};

const std::string kKey = "tskey-auth-kAbCdEf1CNTRL-0123456789abcdefghijklmnopqrstuv";

struct Fixture {
  FakeProvider provider;
  cwc::test::FakeStorage storage;
  cwc::test::FakeClock clock;
  RemoteAccess remote{provider, storage, clock};
};

}  // namespace

void setUp() {}
void tearDown() {}

void test_remote_access_is_off_by_default_and_never_connects() {
  Fixture f;
  f.remote.begin("catwandconnect-1a2b");
  f.remote.tick(true);
  f.clock.advance(60000);
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(State::Off, f.remote.status().state);
  TEST_ASSERT_FALSE(f.remote.status().enabled);
  TEST_ASSERT_TRUE(f.provider.calls.empty());
}

void test_turned_on_it_joins_once_the_wifi_is_up() {
  Fixture f;
  f.remote.begin("catwandconnect-1a2b");
  TEST_ASSERT_EQUAL(Result::Ok, f.remote.turnOn(kKey));
  f.remote.tick(false);
  TEST_ASSERT_TRUE(f.provider.calls.empty());
  TEST_ASSERT_EQUAL(State::Connecting, f.remote.status().state);
  TEST_ASSERT_TRUE(f.remote.status().enabled);

  f.remote.tick(true);
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(1, f.provider.calls.size());
  TEST_ASSERT_EQUAL_STRING(("start " + kKey + " as catwandconnect-1a2b").c_str(), f.provider.calls[0].c_str());
  f.provider.reported.link = Link::Connecting;
  TEST_ASSERT_EQUAL(State::Connecting, f.remote.status().state);
}

void test_connected_it_says_whether_the_path_is_direct_and_gives_its_address() {
  Fixture f;
  f.remote.begin("minou");
  f.remote.turnOn(kKey);
  f.remote.tick(true);
  f.provider.reported = {Link::Connected, false, (100u << 24) | (101u << 16) | (2u << 8) | 3u, 10, 1767225600};
  Status s = f.remote.status();
  TEST_ASSERT_EQUAL(State::ConnectedRelay, s.state);
  TEST_ASSERT_EQUAL_STRING("100.101.2.3", s.address.c_str());
  TEST_ASSERT_EQUAL_STRING("minou", s.deviceName.c_str());
  TEST_ASSERT_EQUAL_STRING("tailscale", s.provider);
  TEST_ASSERT_TRUE(s.routes);
  TEST_ASSERT_EQUAL_INT64(1767225600, s.keyExpiry);

  f.provider.reported.direct = true;
  TEST_ASSERT_EQUAL(State::ConnectedDirect, f.remote.status().state);
}

void test_the_setting_and_its_key_survive_a_restart() {
  Fixture f;
  f.remote.begin("minou");
  f.remote.turnOn(kKey);

  FakeProvider provider;
  RemoteAccess restarted(provider, f.storage, f.clock);
  restarted.begin("minou");
  TEST_ASSERT_TRUE(restarted.status().enabled);
  restarted.tick(true);
  TEST_ASSERT_EQUAL(1, provider.calls.size());
  TEST_ASSERT_EQUAL_STRING(("start " + kKey + " as minou").c_str(), provider.calls[0].c_str());
}

bool storageHolds(const cwc::test::FakeStorage& storage, const std::string& text) {
  for (const auto& [key, bytes] : storage.blobs) {
    if (std::string(bytes.begin(), bytes.end()).find(text) != std::string::npos) return true;
  }
  return false;
}

void test_turning_it_off_disconnects_and_forgets_the_key() {
  Fixture f;
  f.remote.begin("minou");
  f.remote.turnOn(kKey);
  f.remote.tick(true);
  TEST_ASSERT_TRUE(storageHolds(f.storage, kKey));

  TEST_ASSERT_EQUAL(Result::Ok, f.remote.turnOff());
  TEST_ASSERT_FALSE(storageHolds(f.storage, kKey));
  TEST_ASSERT_EQUAL(State::Off, f.remote.status().state);
  f.remote.tick(true);
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(3, f.provider.calls.size());
  TEST_ASSERT_EQUAL_STRING("stop", f.provider.calls[1].c_str());
  TEST_ASSERT_EQUAL_STRING("forget", f.provider.calls[2].c_str());

  FakeProvider provider;
  RemoteAccess restarted(provider, f.storage, f.clock);
  restarted.begin("minou");
  restarted.tick(true);
  TEST_ASSERT_FALSE(restarted.status().enabled);
  TEST_ASSERT_TRUE(provider.calls.empty());
}

void test_turning_it_off_before_it_joined_still_forgets_the_device() {
  Fixture f;
  f.remote.begin("minou");
  f.remote.turnOn(kKey);
  f.remote.turnOff();
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(2, f.provider.calls.size());
  TEST_ASSERT_EQUAL_STRING("stop", f.provider.calls[0].c_str());
  TEST_ASSERT_EQUAL_STRING("forget", f.provider.calls[1].c_str());
}

void test_a_key_that_is_not_an_auth_key_is_refused_and_nothing_is_saved() {
  Fixture f;
  f.remote.begin("minou");
  for (const std::string& key : {std::string(""), std::string("hello"), std::string("tskey-"),
                                 std::string("tskey-auth-abc def"), std::string("tskey-auth-") + std::string(120, 'a'),
                                 std::string("tskey-auth-abc\"}")}) {
    TEST_ASSERT_EQUAL(Result::InvalidKey, f.remote.turnOn(key));
  }
  TEST_ASSERT_TRUE(f.storage.blobs.empty());
  TEST_ASSERT_FALSE(f.remote.status().enabled);
  TEST_ASSERT_TRUE(validKey(kTailscale, kKey));
  TEST_ASSERT_TRUE(validKey(kTailscale, "tskey-auth-k123-ABC"));
}

void test_a_chip_without_a_client_reports_unsupported_and_refuses_to_turn_on() {
  Fixture f;
  f.provider.isAvailable = false;
  f.remote.begin("minou");
  TEST_ASSERT_EQUAL(State::Unsupported, f.remote.status().state);
  TEST_ASSERT_EQUAL(Result::Unsupported, f.remote.turnOn(kKey));
  f.remote.tick(true);
  TEST_ASSERT_TRUE(f.provider.calls.empty());
  TEST_ASSERT_EQUAL_STRING("unsupported", errorCode(Result::Unsupported));
  TEST_ASSERT_EQUAL_STRING("invalid_key", errorCode(Result::InvalidKey));
}

void test_a_rejected_key_says_key_expired() {
  Fixture f;
  f.remote.begin("minou");
  f.remote.turnOn(kKey);
  f.remote.tick(true);
  f.provider.reported.link = Link::KeyRejected;
  TEST_ASSERT_EQUAL(State::KeyExpired, f.remote.status().state);
  TEST_ASSERT_EQUAL_STRING("key_expired", stateName(State::KeyExpired));
}

void test_a_client_that_cannot_start_is_an_error_retried_later() {
  Fixture f;
  f.provider.startWorks = false;
  f.remote.begin("minou");
  f.remote.turnOn(kKey);
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(State::Error, f.remote.status().state);
  f.clock.advance(RemoteAccess::kRetryMs - 1);
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(1, f.provider.calls.size());

  f.provider.startWorks = true;
  f.clock.advance(1);
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(2, f.provider.calls.size());
  TEST_ASSERT_EQUAL(State::Connecting, f.remote.status().state);
  f.provider.reported.link = Link::Failed;
  TEST_ASSERT_EQUAL(State::Error, f.remote.status().state);
}

void test_when_the_wifi_comes_back_the_client_reconnects_once() {
  Fixture f;
  f.remote.begin("minou");
  f.remote.turnOn(kKey);
  f.remote.tick(true);
  f.remote.tick(false);
  f.remote.tick(false);
  f.remote.tick(true);
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(2, f.provider.calls.size());
  TEST_ASSERT_EQUAL_STRING("networkChanged", f.provider.calls[1].c_str());
}

void test_a_new_key_while_on_joins_again_with_it() {
  Fixture f;
  const std::string newKey = "tskey-auth-kNew2CNTRL-abcdef";
  f.remote.begin("minou");
  f.remote.turnOn(kKey);
  f.remote.tick(true);
  f.provider.reported.link = Link::KeyRejected;

  TEST_ASSERT_EQUAL(Result::Ok, f.remote.turnOn(newKey));
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(4, f.provider.calls.size());
  TEST_ASSERT_EQUAL_STRING("stop", f.provider.calls[1].c_str());
  TEST_ASSERT_EQUAL_STRING("forget", f.provider.calls[2].c_str());
  TEST_ASSERT_EQUAL_STRING(("start " + newKey + " as minou").c_str(), f.provider.calls[3].c_str());
  TEST_ASSERT_FALSE(storageHolds(f.storage, kKey));
}

void test_an_unreadable_record_leaves_remote_access_off() {
  Fixture f;
  f.storage.blobs["remote"] = std::vector<uint8_t>(123, 0x7f);
  f.remote.begin("minou");
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(State::Off, f.remote.status().state);
  TEST_ASSERT_TRUE(f.provider.calls.empty());
}

void test_tailnet_addresses_are_100_64_0_0_slash_10() {
  auto ip = [](uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return a << 24 | b << 16 | c << 8 | d; };
  TEST_ASSERT_TRUE(isTailnetAddress(ip(100, 64, 0, 1)));
  TEST_ASSERT_TRUE(isTailnetAddress(ip(100, 101, 59, 73)));
  TEST_ASSERT_TRUE(isTailnetAddress(ip(100, 127, 255, 254)));
  TEST_ASSERT_FALSE(isTailnetAddress(ip(100, 63, 255, 255)));
  TEST_ASSERT_FALSE(isTailnetAddress(ip(100, 128, 0, 1)));
  TEST_ASSERT_FALSE(isTailnetAddress(ip(192, 168, 1, 62)));
  TEST_ASSERT_FALSE(isTailnetAddress(0));
}

// --- NetBird, the second provider (#266) ---------------------------------------

const std::string kSetupKey = "A616097E-FCF0-48FA-9354-CA4A61142761";

struct TwoProviders {
  FakeProvider tailscale{"tailscale", true};
  FakeProvider netbird{"netbird", false, true};
  cwc::test::FakeStorage storage;
  cwc::test::FakeClock clock;
  RemoteAccess remote{{&tailscale, &netbird}, storage, clock};
};

uint32_t ip(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return a << 24 | b << 16 | c << 8 | d; }

void test_netbird_setup_keys_are_uuids() {
  TEST_ASSERT_TRUE(validKey(kNetbird, kSetupKey));
  TEST_ASSERT_TRUE(validKey(kNetbird, "a616097e-fcf0-48fa-9354-ca4a61142761"));
  for (const char* key : {"", "A616097E", "A616097E-FCF0-48FA-9354-CA4A6114276", "A616097E-FCF0-48FA-9354-CA4A611427611",
                          "A616097EFCF0-48FA-9354-CA4A61142761-", "G616097E-FCF0-48FA-9354-CA4A61142761",
                          "A616097E FCF0-48FA-9354-CA4A61142761"}) {
    TEST_ASSERT_FALSE_MESSAGE(validKey(kNetbird, key), key);
  }
  // Each provider's keys only.
  TEST_ASSERT_FALSE(validKey(kNetbird, kKey));
  TEST_ASSERT_FALSE(validKey(kTailscale, kSetupKey));
  TEST_ASSERT_FALSE(validKey("headscale", kKey));
}

void test_management_urls_are_https_with_a_host_and_an_optional_port() {
  for (const char* url : {"https://api.netbird.io", "https://netbird.example.com:33073", "https://nb.example.com/",
                          "https://192.168.1.10:443", "https://my-server.lan"}) {
    TEST_ASSERT_TRUE_MESSAGE(validServer(url), url);
  }
  for (const char* url : {"", "api.netbird.io", "http://api.netbird.io", "https://", "https://:443",
                          "https://example.com:0", "https://example.com:65536", "https://example.com:44a",
                          "https://example.com/api", "https://exa mple.com", "https://example.com\"",
                          "https://user@example.com"}) {
    TEST_ASSERT_FALSE_MESSAGE(validServer(url), url);
  }
  TEST_ASSERT_FALSE(validServer("https://" + std::string(120, 'a') + ".com"));
}

void test_tailscale_is_the_default_choice_and_both_providers_are_listed() {
  TwoProviders f;
  f.netbird.isAvailable = false;
  f.remote.begin("minou");
  Status s = f.remote.status();
  TEST_ASSERT_EQUAL_STRING("tailscale", s.provider);
  TEST_ASSERT_EQUAL(2, s.providers.size());
  TEST_ASSERT_EQUAL_STRING("tailscale", s.providers[0].id);
  TEST_ASSERT_TRUE(s.providers[0].available);
  TEST_ASSERT_TRUE(s.providers[0].routes);
  TEST_ASSERT_EQUAL_STRING("netbird", s.providers[1].id);
  TEST_ASSERT_FALSE(s.providers[1].available);
  TEST_ASSERT_FALSE(s.providers[1].routes);
}

void test_turned_on_with_netbird_it_joins_netbird_cloud_by_default() {
  TwoProviders f;
  f.remote.begin("minou");
  TEST_ASSERT_EQUAL(Result::Ok, f.remote.turnOn(kNetbird, kSetupKey));
  f.remote.tick(true);
  TEST_ASSERT_TRUE(f.tailscale.calls.empty());
  TEST_ASSERT_EQUAL(1, f.netbird.calls.size());
  TEST_ASSERT_EQUAL_STRING(("start " + kSetupKey + " as minou at https://api.netbird.io").c_str(),
                           f.netbird.calls[0].c_str());
  f.netbird.reported = {Link::Connected, false, ip(100, 92, 4, 7), 16, 0};
  Status s = f.remote.status();
  TEST_ASSERT_EQUAL(State::ConnectedRelay, s.state);
  TEST_ASSERT_EQUAL_STRING("netbird", s.provider);
  TEST_ASSERT_FALSE(s.routes);
  TEST_ASSERT_EQUAL_STRING("https://api.netbird.io", s.server.c_str());
  TEST_ASSERT_EQUAL_STRING("100.92.4.7", s.address.c_str());
  TEST_ASSERT_EQUAL(16, s.prefixLength);
}

void test_a_self_hosted_netbird_server_is_used_and_kept_across_a_restart() {
  TwoProviders f;
  f.remote.begin("minou");
  TEST_ASSERT_EQUAL(Result::Ok, f.remote.turnOn(kNetbird, kSetupKey, "https://netbird.example.com:33073"));

  FakeProvider tailscale{"tailscale"};
  FakeProvider netbird{"netbird", false, true};
  RemoteAccess restarted({&tailscale, &netbird}, f.storage, f.clock);
  restarted.begin("minou");
  TEST_ASSERT_TRUE(restarted.status().enabled);
  TEST_ASSERT_EQUAL_STRING("netbird", restarted.status().provider);
  restarted.tick(true);
  TEST_ASSERT_EQUAL(1, netbird.calls.size());
  TEST_ASSERT_EQUAL_STRING(("start " + kSetupKey + " as minou at https://netbird.example.com:33073").c_str(),
                           netbird.calls[0].c_str());
  TEST_ASSERT_TRUE(tailscale.calls.empty());
}

void test_a_wrong_key_server_or_provider_is_refused_and_nothing_is_saved() {
  TwoProviders f;
  f.remote.begin("minou");
  TEST_ASSERT_EQUAL(Result::InvalidKey, f.remote.turnOn(kNetbird, kKey));
  TEST_ASSERT_EQUAL(Result::InvalidKey, f.remote.turnOn(kTailscale, kSetupKey));
  TEST_ASSERT_EQUAL(Result::InvalidServer, f.remote.turnOn(kNetbird, kSetupKey, "http://netbird.example.com"));
  TEST_ASSERT_EQUAL(Result::UnknownProvider, f.remote.turnOn("headscale", kKey));
  TEST_ASSERT_TRUE(f.storage.blobs.empty());
  TEST_ASSERT_FALSE(f.remote.status().enabled);
  TEST_ASSERT_EQUAL_STRING("invalid_url", errorCode(Result::InvalidServer));
  TEST_ASSERT_EQUAL_STRING("invalid_provider", errorCode(Result::UnknownProvider));
}

void test_a_provider_without_a_client_on_this_chip_is_refused() {
  TwoProviders f;
  f.netbird.isAvailable = false;
  f.remote.begin("minou");
  TEST_ASSERT_EQUAL(Result::Unsupported, f.remote.turnOn(kNetbird, kSetupKey));
  TEST_ASSERT_FALSE(f.remote.status().enabled);
}

void test_switching_provider_leaves_the_first_one_then_joins_the_other() {
  TwoProviders f;
  f.remote.begin("minou");
  f.remote.turnOn(kKey);
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(Result::Ok, f.remote.turnOn(kNetbird, kSetupKey));
  TEST_ASSERT_FALSE(storageHolds(f.storage, kKey));
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(3, f.tailscale.calls.size());
  TEST_ASSERT_EQUAL_STRING("stop", f.tailscale.calls[1].c_str());
  TEST_ASSERT_EQUAL_STRING("forget", f.tailscale.calls[2].c_str());
  TEST_ASSERT_EQUAL(1, f.netbird.calls.size());
  TEST_ASSERT_EQUAL_STRING("netbird", f.remote.status().provider);
}

void test_turned_off_netbird_is_left_and_forgotten_but_stays_the_choice() {
  TwoProviders f;
  f.remote.begin("minou");
  f.remote.turnOn(kNetbird, kSetupKey, "https://netbird.example.com");
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(Result::Ok, f.remote.turnOff());
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(3, f.netbird.calls.size());
  TEST_ASSERT_EQUAL_STRING("stop", f.netbird.calls[1].c_str());
  TEST_ASSERT_EQUAL_STRING("forget", f.netbird.calls[2].c_str());
  TEST_ASSERT_FALSE(storageHolds(f.storage, kSetupKey));
  TEST_ASSERT_EQUAL(State::Off, f.remote.status().state);
  TEST_ASSERT_EQUAL_STRING("netbird", f.remote.status().provider);
  TEST_ASSERT_EQUAL_STRING("https://netbird.example.com", f.remote.status().server.c_str());
}

// netbird_lite starts once per boot: after it ran, a new start needs a restart.
void test_after_netbird_ran_another_start_asks_for_a_restart() {
  TwoProviders f;
  f.remote.begin("minou");
  f.remote.turnOn(kNetbird, kSetupKey);
  f.remote.tick(true);
  f.remote.turnOff();
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(State::Off, f.remote.status().state);

  const std::string newKey = "B616097E-FCF0-48FA-9354-CA4A61142762";
  TEST_ASSERT_EQUAL(Result::Ok, f.remote.turnOn(kNetbird, newKey));
  f.remote.tick(true);
  f.clock.advance(RemoteAccess::kRetryMs);
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(3, f.netbird.calls.size());
  TEST_ASSERT_EQUAL(State::RestartRequired, f.remote.status().state);
  TEST_ASSERT_EQUAL_STRING("restart_required", stateName(State::RestartRequired));

  // Switching to Tailscale too: NetBird's interface stays until the restart.
  TEST_ASSERT_EQUAL(Result::Ok, f.remote.turnOn(kTailscale, kKey));
  f.remote.tick(true);
  TEST_ASSERT_TRUE(f.tailscale.calls.empty());
  TEST_ASSERT_EQUAL(State::RestartRequired, f.remote.status().state);

  // After the restart it starts.
  FakeProvider tailscale{"tailscale"};
  FakeProvider netbird{"netbird", false, true};
  RemoteAccess restarted({&tailscale, &netbird}, f.storage, f.clock);
  restarted.begin("minou");
  restarted.tick(true);
  TEST_ASSERT_EQUAL(1, tailscale.calls.size());
  TEST_ASSERT_EQUAL(State::Connecting, restarted.status().state);
}

void test_tailscale_can_start_again_in_the_same_boot() {
  TwoProviders f;
  f.remote.begin("minou");
  f.remote.turnOn(kKey);
  f.remote.tick(true);
  f.remote.turnOff();
  f.remote.tick(true);
  f.remote.turnOn(kKey);
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(4, f.tailscale.calls.size());
  TEST_ASSERT_EQUAL(State::Connecting, f.remote.status().state);
}

// Records saved before NetBird (version 1: Tailscale only) keep Tailscale on.
void test_a_record_from_before_netbird_keeps_tailscale_on() {
  TwoProviders f;
  struct {
    uint8_t version = 1;
    uint8_t enabled = 1;
    uint8_t keyLength = 0;
    char key[120] = {};
  } v1;
  v1.keyLength = static_cast<uint8_t>(kKey.size());
  kKey.copy(v1.key, kKey.size());
  f.storage.blobs["remote"].assign(reinterpret_cast<uint8_t*>(&v1), reinterpret_cast<uint8_t*>(&v1) + sizeof(v1));

  f.remote.begin("minou");
  TEST_ASSERT_TRUE(f.remote.status().enabled);
  TEST_ASSERT_EQUAL_STRING("tailscale", f.remote.status().provider);
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(1, f.tailscale.calls.size());
  TEST_ASSERT_EQUAL_STRING(("start " + kKey + " as minou").c_str(), f.tailscale.calls[0].c_str());
  // Rewritten in the current format.
  TEST_ASSERT_NOT_EQUAL(sizeof(v1), f.storage.blobs["remote"].size());
  FakeProvider tailscale{"tailscale"};
  FakeProvider netbird{"netbird", false, true};
  RemoteAccess restarted({&tailscale, &netbird}, f.storage, f.clock);
  restarted.begin("minou");
  TEST_ASSERT_TRUE(restarted.status().enabled);
}

void test_requests_from_the_netbird_network_come_over_remote_access() {
  Status s;
  TEST_ASSERT_TRUE(viaRemoteAccess(s, ip(100, 92, 4, 8)));
  TEST_ASSERT_FALSE(viaRemoteAccess(s, ip(192, 168, 1, 20)));
  TEST_ASSERT_FALSE(viaRemoteAccess(s, ip(10, 20, 0, 9)));
  // A self-hosted NetBird network on another range.
  s.address = "10.20.0.5";
  s.prefixLength = 16;
  TEST_ASSERT_TRUE(viaRemoteAccess(s, ip(10, 20, 0, 9)));
  TEST_ASSERT_TRUE(viaRemoteAccess(s, ip(10, 20, 255, 1)));
  TEST_ASSERT_FALSE(viaRemoteAccess(s, ip(10, 21, 0, 9)));
  TEST_ASSERT_FALSE(viaRemoteAccess(s, ip(192, 168, 1, 20)));
}

// --- Tailscale with the owner's own Headscale server -----------------------------

const std::string kHeadscaleKey = "hskey-auth-0a1B2c3D4e5F-" + std::string(63, 'x') + "_";
const std::string kHeadscale = "https://headscale.example.com";

void test_headscale_keys_need_the_owners_server_and_tailscale_keys_refuse_it() {
  TEST_ASSERT_TRUE(validKey(kTailscale, kHeadscaleKey, kHeadscale));
  // Headscale before 0.28: 48 hexadecimal digits.
  TEST_ASSERT_TRUE(validKey(kTailscale, "0123456789abcdef0123456789abcdef0123456789abcdef", kHeadscale));
  TEST_ASSERT_FALSE(validKey(kTailscale, kHeadscaleKey));
  TEST_ASSERT_FALSE(validKey(kTailscale, kKey, kHeadscale));
  for (const std::string& key : {std::string(""), std::string("short"), "hskey-api-" + std::string(40, 'a'),
                                 std::string("0123456789abcdef 0123456789abcdef"), std::string(121, 'a')}) {
    TEST_ASSERT_FALSE_MESSAGE(validKey(kTailscale, key, kHeadscale), key.c_str());
  }
}

void test_a_wrong_headscale_address_says_what_is_wrong() {
  TEST_ASSERT_EQUAL(Result::Ok, checkServer(kTailscale, ""));  // Tailscale's own
  TEST_ASSERT_EQUAL(Result::Ok, checkServer(kTailscale, kHeadscale));
  TEST_ASSERT_EQUAL(Result::Ok, checkServer(kTailscale, "https://headscale.example.com:8443/"));
  TEST_ASSERT_EQUAL(Result::ServerNotHttps, checkServer(kTailscale, "http://headscale.example.com"));
  TEST_ASSERT_EQUAL(Result::ServerNotHttps, checkServer(kTailscale, "headscale.example.com"));
  TEST_ASSERT_EQUAL(Result::ServerHasPath, checkServer(kTailscale, "https://example.com/headscale"));
  TEST_ASSERT_EQUAL(Result::InvalidServer, checkServer(kTailscale, "https://headscale.example.com:0"));
  TEST_ASSERT_EQUAL(Result::InvalidServer, checkServer(kTailscale, "https://exa mple.com"));
  TEST_ASSERT_EQUAL(Result::InvalidServer, checkServer(kTailscale, "https://-example-.com"));
  TEST_ASSERT_EQUAL(Result::InvalidServer, checkServer(kTailscale, "https://example..com"));
  // The client keeps a host name of 63 characters at most.
  const std::string host63 = std::string(59, 'a') + ".com";
  TEST_ASSERT_EQUAL(Result::Ok, checkServer(kTailscale, "https://" + host63));
  TEST_ASSERT_EQUAL(Result::ServerTooLong, checkServer(kTailscale, "https://a" + host63));
  TEST_ASSERT_EQUAL_STRING("url_too_long", errorCode(Result::ServerTooLong));
  TEST_ASSERT_EQUAL_STRING("url_not_https", errorCode(Result::ServerNotHttps));
  TEST_ASSERT_EQUAL_STRING("url_path", errorCode(Result::ServerHasPath));
}

void test_a_server_address_splits_into_its_host_and_port() {
  TEST_ASSERT_EQUAL_STRING("headscale.example.com", serverHost(kHeadscale).c_str());
  TEST_ASSERT_EQUAL(443, serverPort(kHeadscale));
  TEST_ASSERT_EQUAL_STRING("headscale.example.com", serverHost("https://headscale.example.com:8443/").c_str());
  TEST_ASSERT_EQUAL(8443, serverPort("https://headscale.example.com:8443/"));
}

void test_tailscale_joins_the_owners_headscale_server_and_keeps_it_across_a_restart() {
  TwoProviders f;
  f.remote.begin("minou");
  TEST_ASSERT_EQUAL(Result::Ok, f.remote.turnOn(kTailscale, kHeadscaleKey, kHeadscale));
  f.remote.tick(true);
  const std::string started = "start " + kHeadscaleKey + " as minou at " + kHeadscale;
  TEST_ASSERT_EQUAL_STRING(started.c_str(), f.tailscale.calls[0].c_str());
  TEST_ASSERT_EQUAL_STRING(kHeadscale.c_str(), f.remote.status().server.c_str());

  FakeProvider tailscale{"tailscale"};
  FakeProvider netbird{"netbird", false, true};
  RemoteAccess restarted({&tailscale, &netbird}, f.storage, f.clock);
  restarted.begin("minou");
  restarted.tick(true);
  TEST_ASSERT_EQUAL(1, tailscale.calls.size());
  TEST_ASSERT_EQUAL_STRING(started.c_str(), tailscale.calls[0].c_str());
}

void test_changing_the_headscale_server_forgets_the_device_keys() {
  TwoProviders f;
  f.remote.begin("minou");
  f.remote.turnOn(kTailscale, kKey);
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(Result::Ok, f.remote.turnOn(kTailscale, kHeadscaleKey, kHeadscale));
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(4, f.tailscale.calls.size());
  TEST_ASSERT_EQUAL_STRING("stop", f.tailscale.calls[1].c_str());
  TEST_ASSERT_EQUAL_STRING("forget", f.tailscale.calls[2].c_str());

  // And back to Tailscale's own server.
  TEST_ASSERT_EQUAL(Result::Ok, f.remote.turnOn(kTailscale, kKey, ""));
  f.remote.tick(true);
  TEST_ASSERT_EQUAL_STRING("forget", f.tailscale.calls[5].c_str());
  TEST_ASSERT_EQUAL_STRING(("start " + kKey + " as minou").c_str(), f.tailscale.calls[6].c_str());
  TEST_ASSERT_EQUAL_STRING("", f.remote.status().server.c_str());
}

void test_an_unusable_saved_server_never_falls_back_to_tailscales() {
  TwoProviders f;
  f.remote.begin("minou");
  f.remote.turnOn(kTailscale, kHeadscaleKey, kHeadscale);
  auto& record = f.storage.blobs["remote"];
  const std::string https = "https://h";
  auto at = std::search(record.begin(), record.end(), https.begin(), https.end());
  TEST_ASSERT_TRUE(at != record.end());
  at[4] = 'x';

  FakeProvider tailscale{"tailscale"};
  FakeProvider netbird{"netbird", false, true};
  RemoteAccess restarted({&tailscale, &netbird}, f.storage, f.clock);
  restarted.begin("minou");
  restarted.tick(true);
  TEST_ASSERT_TRUE(tailscale.calls.empty());
  TEST_ASSERT_EQUAL(State::Off, restarted.status().state);
}

void test_the_servers_public_key_is_read_from_its_key_page() {
  const std::string hex = "00112233445566778899aabbccddeeff102132435465768798a9bacbdcedfe0f";
  uint8_t key[32] = {};
  TEST_ASSERT_TRUE(parseServerKey("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n\r\n"
                                  "{\"legacyPublicKey\":\"mkey:" + std::string(64, '0') + "\",\"publicKey\":\"mkey:" + hex + "\"}\n",
                                  key));
  TEST_ASSERT_EQUAL_HEX8(0x00, key[0]);
  TEST_ASSERT_EQUAL_HEX8(0x11, key[1]);
  TEST_ASSERT_EQUAL_HEX8(0x0f, key[31]);
  TEST_ASSERT_TRUE(parseServerKey("HTTP/1.1 200 OK\r\n\r\n{ \"publicKey\" : \"mkey:" + hex + "\" }", key));
  // Cut short, another answer, no key, or an all-zero key.
  TEST_ASSERT_FALSE(parseServerKey("HTTP/1.1 200 OK\r\n\r\n{\"publicKey\":\"mkey:0011", key));
  TEST_ASSERT_FALSE(parseServerKey("HTTP/1.1 302 Found\r\n\r\n{\"publicKey\":\"mkey:" + hex + "\"}", key));
  TEST_ASSERT_FALSE(parseServerKey("HTTP/1.1 200 OK\r\n\r\n<html>Welcome</html>", key));
  TEST_ASSERT_FALSE(parseServerKey("HTTP/1.1 200 OK\r\n\r\n{\"publicKey\":\"mkey:" + std::string(64, '0') + "\"}", key));
  TEST_ASSERT_FALSE(parseServerKey("", key));
  TEST_ASSERT_FALSE(parseServerKey("HTTP/1.", key));  // the first bytes only
}

void test_the_netbird_errors_logged_leave_out_the_owners_server() {
  // The log goes into the Diagnostic report.
  for (const char* error : {"Connection to management nb.example.org failed", "Signal connection to nb.example.org failed",
                            "Unsupported signal protocol for http://nb.example.org (HTTPS only)",
                            "Cannot parse signal URI nb.example.org", "Login failed (nb.example.org said no)",
                            "GetServerKey failed (nb.example.org)", "Setting the NetBird address nb.example.org failed, reconnecting",
                            "A new message about nb.example.org"}) {
    const std::string text = netbirdErrorText(error);
    TEST_ASSERT_TRUE_MESSAGE(text.find("example") == std::string::npos, error);
    TEST_ASSERT_FALSE_MESSAGE(text.empty(), error);
  }
  TEST_ASSERT_EQUAL_STRING("signal server unreachable", netbirdErrorText("Signal connection to a.b failed").c_str());
  TEST_ASSERT_EQUAL_STRING("Login failed", netbirdErrorText("Login failed (setup key is invalid)").c_str());
  TEST_ASSERT_EQUAL_STRING("Management connection lost", netbirdErrorText("Management connection lost").c_str());
  TEST_ASSERT_EQUAL_STRING("", netbirdErrorText("").c_str());
}

void test_the_provider_can_say_what_is_wrong() {
  Fixture f;
  f.remote.begin("minou");
  TEST_ASSERT_EQUAL_STRING("", f.remote.status().problem);
  f.remote.turnOn(kKey);
  f.remote.tick(true);
  f.provider.reported.link = Link::Connecting;
  f.provider.reported.problem = kServerUnreachable;
  TEST_ASSERT_EQUAL(State::Connecting, f.remote.status().state);
  TEST_ASSERT_EQUAL_STRING("server_unreachable", f.remote.status().problem);
  f.remote.turnOff();
  TEST_ASSERT_EQUAL_STRING("", f.remote.status().problem);
}

// --- The owner's own WireGuard server ----------------------------------------------

const std::string kWgPrivate = "yAnz5TF+lXXJte14tji3zlMNq+hd2rYUIgJBgB3fBmk=";
const std::string kWgConfig =
    "[Interface]\nPrivateKey = " + kWgPrivate + "\nAddress = 10.8.0.5/24\nDNS = 10.8.0.1\n\n[Peer]\n"
    "PublicKey = xTIBA5rboUvnH4htodjb6e697QjLERt1NAB4mZqp8Dg=\nAllowedIPs = 10.8.0.0/24\n"
    "Endpoint = vpn.example.com:51820\n";

struct WithWireguard {
  FakeProvider tailscale{"tailscale", true};
  FakeProvider wireguard{"wireguard", false};
  cwc::test::FakeStorage storage;
  cwc::test::FakeClock clock;
  RemoteAccess remote{{&tailscale, &wireguard}, storage, clock};
};

void test_wireguard_starts_with_the_pasted_configuration() {
  WithWireguard f;
  f.remote.begin("minou");
  TEST_ASSERT_EQUAL(Result::InvalidKey, f.remote.turnOn(kWireguard, kKey));
  TEST_ASSERT_TRUE(f.storage.blobs.empty());
  TEST_ASSERT_EQUAL(Result::Ok, f.remote.turnOn(kWireguard, kWgConfig));
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(1, f.wireguard.calls.size());
  TEST_ASSERT_TRUE(f.wireguard.calls[0].find("PrivateKey=" + kWgPrivate) != std::string::npos);
  TEST_ASSERT_TRUE(f.wireguard.calls[0].find("Address=10.8.0.5/24") != std::string::npos);
  TEST_ASSERT_EQUAL_STRING("", f.remote.status().server.c_str());
}

void test_wireguard_is_neither_a_relay_nor_a_direct_path_to_the_devices() {
  WithWireguard f;
  f.remote.begin("minou");
  f.remote.turnOn(kWireguard, kWgConfig);
  f.remote.tick(true);
  f.wireguard.reported.link = Link::Connected;
  f.wireguard.reported.viaOwnServer = true;
  TEST_ASSERT_EQUAL(State::Connected, f.remote.status().state);
  TEST_ASSERT_EQUAL_STRING("connected", stateName(State::Connected));
}

void test_the_wireguard_configuration_survives_a_restart_and_is_erased_when_off() {
  WithWireguard f;
  f.remote.begin("minou");
  f.remote.turnOn(kWireguard, kWgConfig);
  {
    FakeProvider tailscale{"tailscale"};
    FakeProvider wireguard{"wireguard", false};
    RemoteAccess restarted({&tailscale, &wireguard}, f.storage, f.clock);
    restarted.begin("minou");
    restarted.tick(true);
    TEST_ASSERT_EQUAL(1, wireguard.calls.size());
    TEST_ASSERT_TRUE(wireguard.calls[0].find(kWgPrivate) != std::string::npos);
  }
  TEST_ASSERT_TRUE(storageHolds(f.storage, kWgPrivate));
  f.remote.turnOff();
  TEST_ASSERT_FALSE(storageHolds(f.storage, kWgPrivate));
  TEST_ASSERT_FALSE(storageHolds(f.storage, "vpn.example.com"));
  FakeProvider tailscale{"tailscale"};
  FakeProvider wireguard{"wireguard", false};
  RemoteAccess restarted({&tailscale, &wireguard}, f.storage, f.clock);
  restarted.begin("minou");
  restarted.tick(true);
  TEST_ASSERT_TRUE(wireguard.calls.empty());
  TEST_ASSERT_EQUAL_STRING("wireguard", restarted.status().provider);
}

void test_switching_from_wireguard_erases_its_configuration() {
  WithWireguard f;
  f.remote.begin("minou");
  f.remote.turnOn(kWireguard, kWgConfig);
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(Result::Ok, f.remote.turnOn(kTailscale, kKey));
  TEST_ASSERT_FALSE(storageHolds(f.storage, kWgPrivate));
  f.remote.tick(true);
  TEST_ASSERT_EQUAL_STRING("stop", f.wireguard.calls[1].c_str());
  TEST_ASSERT_EQUAL(1, f.tailscale.calls.size());
}

void test_a_configuration_that_cant_be_saved_is_not_turned_on_at_the_next_restart() {
  WithWireguard f;
  f.remote.begin("minou");
  f.remote.turnOn(kWireguard, kWgConfig);
  f.storage.blobs.erase("wgconf");
  FakeProvider tailscale{"tailscale"};
  FakeProvider wireguard{"wireguard", false};
  RemoteAccess restarted({&tailscale, &wireguard}, f.storage, f.clock);
  restarted.begin("minou");
  restarted.tick(true);
  TEST_ASSERT_EQUAL(State::Off, restarted.status().state);
  TEST_ASSERT_TRUE(wireguard.calls.empty());
}

void test_a_started_provider_is_ticked_while_the_wifi_is_up() {
  WithWireguard f;
  f.remote.begin("minou");
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(0, f.wireguard.ticks);
  f.remote.turnOn(kWireguard, kWgConfig);
  f.remote.tick(true);
  f.remote.tick(true);
  TEST_ASSERT_EQUAL(1, f.wireguard.ticks);
  f.remote.tick(false);
  TEST_ASSERT_EQUAL(1, f.wireguard.ticks);
}

void test_requests_through_the_wireguard_tunnel_come_over_remote_access() {
  WithWireguard f;
  f.remote.begin("minou");
  f.remote.turnOn(kWireguard, kWgConfig);
  f.remote.tick(true);
  f.wireguard.reported = {};
  f.wireguard.reported.link = Link::Connected;
  f.wireguard.reported.address = ip(10, 8, 0, 5);
  f.wireguard.reported.prefixLength = 24;
  f.wireguard.reported.networks = {{ip(10, 8, 0, 0), 24}, {ip(192, 168, 50, 0), 24}};
  Status s = f.remote.status();
  TEST_ASSERT_TRUE(viaRemoteAccess(s, ip(10, 8, 0, 3)));
  TEST_ASSERT_TRUE(viaRemoteAccess(s, ip(192, 168, 50, 9)));
  TEST_ASSERT_FALSE(viaRemoteAccess(s, ip(192, 168, 1, 20)));
  // Whatever its source, a request to the tunnel address came through it.
  TEST_ASSERT_TRUE(viaRemoteAccess(s, ip(172, 16, 0, 9), ip(10, 8, 0, 5)));
  TEST_ASSERT_FALSE(viaRemoteAccess(s, ip(192, 168, 1, 20), ip(192, 168, 1, 57)));
  // Not connected yet: no address, nothing to compare with.
  TEST_ASSERT_FALSE(viaRemoteAccess(Status{}, ip(192, 168, 1, 20), 0));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_remote_access_is_off_by_default_and_never_connects);
  RUN_TEST(test_turned_on_it_joins_once_the_wifi_is_up);
  RUN_TEST(test_connected_it_says_whether_the_path_is_direct_and_gives_its_address);
  RUN_TEST(test_the_setting_and_its_key_survive_a_restart);
  RUN_TEST(test_turning_it_off_disconnects_and_forgets_the_key);
  RUN_TEST(test_turning_it_off_before_it_joined_still_forgets_the_device);
  RUN_TEST(test_a_key_that_is_not_an_auth_key_is_refused_and_nothing_is_saved);
  RUN_TEST(test_a_chip_without_a_client_reports_unsupported_and_refuses_to_turn_on);
  RUN_TEST(test_a_rejected_key_says_key_expired);
  RUN_TEST(test_a_client_that_cannot_start_is_an_error_retried_later);
  RUN_TEST(test_when_the_wifi_comes_back_the_client_reconnects_once);
  RUN_TEST(test_a_new_key_while_on_joins_again_with_it);
  RUN_TEST(test_an_unreadable_record_leaves_remote_access_off);
  RUN_TEST(test_tailnet_addresses_are_100_64_0_0_slash_10);
  RUN_TEST(test_netbird_setup_keys_are_uuids);
  RUN_TEST(test_management_urls_are_https_with_a_host_and_an_optional_port);
  RUN_TEST(test_tailscale_is_the_default_choice_and_both_providers_are_listed);
  RUN_TEST(test_turned_on_with_netbird_it_joins_netbird_cloud_by_default);
  RUN_TEST(test_a_self_hosted_netbird_server_is_used_and_kept_across_a_restart);
  RUN_TEST(test_a_wrong_key_server_or_provider_is_refused_and_nothing_is_saved);
  RUN_TEST(test_a_provider_without_a_client_on_this_chip_is_refused);
  RUN_TEST(test_switching_provider_leaves_the_first_one_then_joins_the_other);
  RUN_TEST(test_turned_off_netbird_is_left_and_forgotten_but_stays_the_choice);
  RUN_TEST(test_after_netbird_ran_another_start_asks_for_a_restart);
  RUN_TEST(test_tailscale_can_start_again_in_the_same_boot);
  RUN_TEST(test_a_record_from_before_netbird_keeps_tailscale_on);
  RUN_TEST(test_requests_from_the_netbird_network_come_over_remote_access);
  RUN_TEST(test_headscale_keys_need_the_owners_server_and_tailscale_keys_refuse_it);
  RUN_TEST(test_a_wrong_headscale_address_says_what_is_wrong);
  RUN_TEST(test_a_server_address_splits_into_its_host_and_port);
  RUN_TEST(test_tailscale_joins_the_owners_headscale_server_and_keeps_it_across_a_restart);
  RUN_TEST(test_changing_the_headscale_server_forgets_the_device_keys);
  RUN_TEST(test_an_unusable_saved_server_never_falls_back_to_tailscales);
  RUN_TEST(test_the_servers_public_key_is_read_from_its_key_page);
  RUN_TEST(test_the_netbird_errors_logged_leave_out_the_owners_server);
  RUN_TEST(test_the_provider_can_say_what_is_wrong);
  RUN_TEST(test_wireguard_starts_with_the_pasted_configuration);
  RUN_TEST(test_wireguard_is_neither_a_relay_nor_a_direct_path_to_the_devices);
  RUN_TEST(test_the_wireguard_configuration_survives_a_restart_and_is_erased_when_off);
  RUN_TEST(test_switching_from_wireguard_erases_its_configuration);
  RUN_TEST(test_a_configuration_that_cant_be_saved_is_not_turned_on_at_the_next_restart);
  RUN_TEST(test_a_started_provider_is_ticked_while_the_wifi_is_up);
  RUN_TEST(test_requests_through_the_wireguard_tunnel_come_over_remote_access);
  return UNITY_END();
}