#include <remote_access/wireguard.h>
#include <unity.h>

#include <string>
#include <vector>

using namespace remote_access;
using namespace remote_access::wireguard;

void setUp() {}
void tearDown() {}

namespace {

uint32_t ip(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return a << 24 | b << 16 | c << 8 | d; }

// Made-up keys: 32 bytes in base64.
const std::string kPrivate = "yAnz5TF+lXXJte14tji3zlMNq+hd2rYUIgJBgB3fBmk=";
const std::string kPublic = "xTIBA5rboUvnH4htodjb6e697QjLERt1NAB4mZqp8Dg=";
const std::string kPreshared = "FpCyhws9cxwWoV4xELtfJvjJN+zQVRPISllRWgeopVE=";

const std::string kUsual =
    "[Interface]\n"
    "PrivateKey = " + kPrivate + "\n"
    "Address = 10.8.0.5/24\n"
    "DNS = 10.8.0.1\n"
    "\n"
    "[Peer]\n"
    "PublicKey = " + kPublic + "\n"
    "PresharedKey = " + kPreshared + "\n"
    "AllowedIPs = 10.8.0.0/24, 192.168.50.0/24\n"
    "PersistentKeepalive = 20\n"
    "Endpoint = vpn.example.com:51820\n";

// kUsual with `from` replaced by `to`.
std::string with(const std::string& from, const std::string& to) {
  std::string text = kUsual;
  const size_t at = text.find(from);
  TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, from.c_str());
  return text.replace(at, from.size(), to);
}

void expectError(const char* code, const std::string& text) {
  Config config;
  const char* got = errorCode(parse(text, config));
  TEST_ASSERT_EQUAL_STRING_MESSAGE(code, got == nullptr ? "ok" : got, text.c_str());
}

Config parsed(const std::string& text) {
  Config config;
  const char* error = errorCode(parse(text, config));
  TEST_ASSERT_NULL_MESSAGE(error, error);
  return config;
}

}  // namespace

// --- Reading a configuration -----------------------------------------------------

void test_a_usual_client_configuration_is_read() {
  Config c = parsed(kUsual);
  TEST_ASSERT_EQUAL_STRING(kPrivate.c_str(), c.privateKey.c_str());
  TEST_ASSERT_EQUAL_STRING(kPublic.c_str(), c.publicKey.c_str());
  TEST_ASSERT_EQUAL_STRING(kPreshared.c_str(), c.presharedKey.c_str());
  TEST_ASSERT_EQUAL_HEX32(ip(10, 8, 0, 5), c.address);
  TEST_ASSERT_EQUAL(24, c.prefix);
  TEST_ASSERT_EQUAL_STRING("vpn.example.com", c.endpointHost.c_str());
  TEST_ASSERT_EQUAL(51820, c.endpointPort);
  TEST_ASSERT_EQUAL(20, c.keepalive);
  TEST_ASSERT_EQUAL(2, c.allowed.size());
  TEST_ASSERT_EQUAL_HEX32(ip(192, 168, 50, 0), c.allowed[1].address);
  TEST_ASSERT_EQUAL(24, c.allowed[1].prefix);
}

void test_what_is_left_out_gets_a_default() {
  Config c = parsed("[Interface]\nPrivateKey=" + kPrivate + "\nAddress=10.8.0.5\n[Peer]\nPublicKey=" + kPublic +
                    "\nAllowedIPs=10.8.0.0/24\nEndpoint=203.0.113.7:443");
  TEST_ASSERT_EQUAL(32, c.prefix);
  TEST_ASSERT_EQUAL(0, c.listenPort);
  TEST_ASSERT_EQUAL(1280, c.mtu);
  TEST_ASSERT_EQUAL(25, c.keepalive);  // the robot sits behind a router
  TEST_ASSERT_EQUAL_STRING("", c.presharedKey.c_str());
  TEST_ASSERT_EQUAL_STRING("203.0.113.7", c.endpointHost.c_str());
  TEST_ASSERT_EQUAL(443, c.endpointPort);
}

void test_spelling_comments_and_line_ends_dont_matter() {
  Config c = parsed("\xEF\xBB\xBF# my robot\r\n  [interface]  \r\nprivatekey=" + kPrivate + "   # keep it\r\nADDRESS = fd00::5/64 , 10.8.0.5/24\r\n"
                    "ListenPort = 51821\r\nMTU=1400\r\nPostUp = echo hi\r\n; done\r\n[PEER]\r\nPublicKey = " + kPublic +
                    "\r\nAllowedIPs = 10.8.0.0/24\r\nAllowedIPs = ::/0, 192.168.50.1\r\nEndpoint = vpn.example.com:51820\r\n");
  TEST_ASSERT_EQUAL_HEX32(ip(10, 8, 0, 5), c.address);
  TEST_ASSERT_EQUAL(51821, c.listenPort);
  TEST_ASSERT_EQUAL(1400, c.mtu);
  TEST_ASSERT_EQUAL(2, c.allowed.size());
  TEST_ASSERT_EQUAL(32, c.allowed[1].prefix);
}

// Some servers export 0 or "off": the robot would then stop being reachable
// once its router forgets the connection. A session lasts 3 minutes at most.
void test_the_keepalive_always_keeps_the_robot_reachable() {
  TEST_ASSERT_EQUAL(25, parsed(with("PersistentKeepalive = 20", "PersistentKeepalive = 0")).keepalive);
  TEST_ASSERT_EQUAL(25, parsed(with("PersistentKeepalive = 20", "PersistentKeepalive = off")).keepalive);
  TEST_ASSERT_EQUAL(120, parsed(with("PersistentKeepalive = 20", "PersistentKeepalive = 3600")).keepalive);
}

void test_each_mistake_has_its_own_error() {
  expectError("wg_empty", "");
  expectError("wg_empty", " \n\n");
  expectError("wg_too_long", kUsual + std::string(kMaxText, '#'));
  expectError("wg_syntax", "hello");
  expectError("wg_syntax", with("DNS = 10.8.0.1", "DNS 10.8.0.1"));
  expectError("wg_syntax", with("[Peer]", "[Pear]"));
  expectError("wg_syntax", "PrivateKey = " + kPrivate + "\n" + kUsual);
  expectError("wg_private_key", with("PrivateKey = " + kPrivate, ""));
  expectError("wg_private_key", with(kPrivate, "abc"));
  expectError("wg_private_key", with(kPrivate, kPrivate.substr(0, 43) + "A"));
  expectError("wg_private_key", with(kPrivate, "yAnz5TF+lXXJte14tji3zlMNq+hd2rYUIgJBgB3fBml="));  // 257 bits
  expectError("wg_public_key", with("PublicKey = " + kPublic, ""));
  expectError("wg_public_key", with(kPublic, "xTIBA5rboUvnH4htodjb6e697QjLERt1NAB4mZqp8D!="));
  expectError("wg_preshared_key", with(kPreshared, "nope"));
  expectError("wg_no_address", with("Address = 10.8.0.5/24", ""));
  expectError("wg_no_address", with("10.8.0.5/24", "fd00::5/64"));
  expectError("wg_address", with("10.8.0.5/24", "10.8.0.256/24"));
  expectError("wg_address", with("10.8.0.5/24", "10.8.0.5/33"));
  expectError("wg_address", with("10.8.0.5/24", "0.0.0.0/24"));
  expectError("wg_address", with("10.8.0.5/24", "10.8.0.5/4"));
  expectError("wg_address", with("10.8.0.5/24", "127.0.0.1/8"));
  expectError("wg_several_addresses", with("10.8.0.5/24", "10.8.0.5/24, 10.9.0.5/24"));
  expectError("wg_no_peer", kUsual.substr(0, kUsual.find("[Peer]")));
  expectError("wg_several_peers", kUsual + "[Peer]\nPublicKey = " + kPublic + "\n");
  expectError("wg_no_endpoint", with("Endpoint = vpn.example.com:51820", ""));
  expectError("wg_endpoint", with("vpn.example.com:51820", "vpn.example.com"));
  expectError("wg_endpoint", with("vpn.example.com:51820", "vpn.example.com:0"));
  expectError("wg_endpoint", with("vpn.example.com:51820", "vpn.example.com:65536"));
  expectError("wg_endpoint", with("vpn.example.com:51820", "https://vpn.example.com:51820"));
  expectError("wg_endpoint", with("vpn.example.com:51820", std::string(kMaxEndpointHost + 1, 'a') + ":51820"));
  expectError("wg_endpoint_ipv6", with("vpn.example.com:51820", "[2001:db8::1]:51820"));
  expectError("wg_allowed_ips", with("192.168.50.0/24", "192.168.50/24"));
  expectError("wg_no_allowed_ips", with("AllowedIPs = 10.8.0.0/24, 192.168.50.0/24", ""));
  expectError("wg_no_allowed_ips", with("10.8.0.0/24, 192.168.50.0/24", "::/0"));
  expectError("wg_number", with("PersistentKeepalive = 20", "PersistentKeepalive = soon"));
  expectError("wg_number", with("DNS = 10.8.0.1", "ListenPort = 70000"));
  expectError("wg_number", with("DNS = 10.8.0.1", "MTU = 9000"));
}

void test_at_most_eight_ranges() {
  std::string ranges = "10.8.0.0/24";
  for (int i = 1; i < 8; ++i) ranges += ", 10." + std::to_string(20 + i) + ".0.0/16";
  TEST_ASSERT_EQUAL(8, parsed(with("10.8.0.0/24, 192.168.50.0/24", ranges)).allowed.size());
  expectError("wg_too_many_ranges", with("10.8.0.0/24, 192.168.50.0/24", ranges + ", 10.99.0.0/16"));
}

// 0.0.0.0/0 is narrowed to the tunnel's own network, which a /32 address
// doesn't tell.
void test_everything_allowed_needs_the_tunnels_network() {
  parsed(with("10.8.0.0/24, 192.168.50.0/24", "0.0.0.0/0"));
  std::string single = with("10.8.0.0/24, 192.168.50.0/24", "0.0.0.0/0, ::/0");
  single.replace(single.find("10.8.0.5/24"), 11, "10.8.0.5/32");
  expectError("wg_allowed_everything", single);
  std::string halves = with("10.8.0.0/24, 192.168.50.0/24", "0.0.0.0/1, 128.0.0.0/1");
  halves.replace(halves.find("10.8.0.5/24"), 11, "10.8.0.5/32");
  expectError("wg_allowed_everything", halves);
}

void test_the_saved_form_reads_back_the_same_and_fits() {
  Config c = parsed(kUsual);
  const std::string saved = serialize(c);
  Config again = parsed(saved);
  TEST_ASSERT_EQUAL_STRING(saved.c_str(), serialize(again).c_str());
  TEST_ASSERT_EQUAL_STRING(kPreshared.c_str(), again.presharedKey.c_str());
  TEST_ASSERT_EQUAL(20, again.keepalive);
  TEST_ASSERT_EQUAL(2, again.allowed.size());

  // The longest one.
  Config longest = c;
  longest.address = ip(100, 100, 100, 100);
  longest.listenPort = 65535;
  longest.endpointHost = std::string(kMaxEndpointHost, 'a');
  longest.endpointPort = 65535;
  longest.keepalive = 120;
  longest.allowed.assign(kMaxRanges, {ip(100, 100, 100, 100), 32});
  TEST_ASSERT_LESS_OR_EQUAL(kMaxSaved, serialize(longest).size());
}

// The robot starts from the saved form: 0.0.0.0/0, what most servers' clients
// have, must survive it.
void test_the_saved_form_keeps_everything_allowed() {
  Config again = parsed(serialize(parsed(with("10.8.0.0/24, 192.168.50.0/24", "0.0.0.0/0"))));
  TEST_ASSERT_EQUAL(1, again.allowed.size());
  TEST_ASSERT_EQUAL(0, again.allowed[0].address);
  TEST_ASSERT_EQUAL(0, again.allowed[0].prefix);
}

void test_keys_decode_to_32_bytes() {
  uint8_t key[32];
  TEST_ASSERT_TRUE(decodeKey(kPrivate, key));
  TEST_ASSERT_EQUAL_HEX8(0xc8, key[0]);
  TEST_ASSERT_EQUAL_HEX8(0x09, key[1]);
  TEST_ASSERT_EQUAL_HEX8(0x69, key[31]);
  TEST_ASSERT_FALSE(decodeKey("", key));
}

// --- What goes through the tunnel ----------------------------------------------------

const std::vector<Network> kHome = {{ip(192, 168, 1, 0), 24}};

bool allows(const Routes& routes, uint32_t address) {
  for (const Network& n : routes.allowed) {
    if (n.contains(address)) return true;
  }
  return false;
}

void test_only_allowed_ips_go_through_the_tunnel() {
  Routes r = routesFor(parsed(kUsual), kHome);
  TEST_ASSERT_FALSE(r.overlapsHome);
  TEST_ASSERT_TRUE(allows(r, ip(10, 8, 0, 3)));
  TEST_ASSERT_TRUE(allows(r, ip(192, 168, 50, 9)));
  TEST_ASSERT_FALSE(allows(r, ip(10, 9, 0, 1)));
  TEST_ASSERT_FALSE(allows(r, ip(192, 168, 1, 20)));
  TEST_ASSERT_FALSE(allows(r, ip(8, 8, 8, 8)));
}

void test_everything_means_the_tunnels_own_network_only() {
  for (const char* all : {"0.0.0.0/0", "0.0.0.0/1, 128.0.0.0/1"}) {
    Routes r = routesFor(parsed(with("10.8.0.0/24, 192.168.50.0/24", all)), kHome);
    TEST_ASSERT_FALSE(r.overlapsHome);
    TEST_ASSERT_EQUAL(1, r.allowed.size());
    TEST_ASSERT_FALSE(r.leftOut);  // nothing to tell the owner about
    TEST_ASSERT_TRUE(allows(r, ip(10, 8, 0, 1)));
    TEST_ASSERT_FALSE(allows(r, ip(8, 8, 8, 8)));
    TEST_ASSERT_FALSE(allows(r, ip(192, 168, 1, 20)));
  }
}

void test_a_range_that_covers_the_home_network_is_left_out() {
  Routes r = routesFor(parsed(with("192.168.50.0/24", "192.168.0.0/16")), kHome);
  TEST_ASSERT_FALSE(r.overlapsHome);
  TEST_ASSERT_TRUE(allows(r, ip(10, 8, 0, 3)));
  TEST_ASSERT_FALSE(allows(r, ip(192, 168, 1, 20)));
  TEST_ASSERT_FALSE(allows(r, ip(192, 168, 50, 9)));
  TEST_ASSERT_TRUE(r.leftOut);

  // It also holds the tunnel's network: that part stays.
  r = routesFor(parsed(with("10.8.0.0/24, 192.168.50.0/24", "10.0.0.0/8")), {{ip(10, 0, 1, 0), 24}});
  TEST_ASSERT_FALSE(r.overlapsHome);
  TEST_ASSERT_TRUE(allows(r, ip(10, 8, 0, 3)));
  TEST_ASSERT_FALSE(allows(r, ip(10, 0, 1, 20)));
  TEST_ASSERT_FALSE(allows(r, ip(10, 9, 0, 3)));
}

void test_a_tunnel_on_the_home_networks_addresses_is_refused() {
  TEST_ASSERT_TRUE(routesFor(parsed(kUsual), {{ip(10, 8, 0, 0), 24}}).overlapsHome);
  TEST_ASSERT_TRUE(routesFor(parsed(kUsual), {{ip(10, 0, 0, 0), 8}}).overlapsHome);
  TEST_ASSERT_TRUE(routesFor(parsed(with("10.8.0.5/24", "10.8.0.5/16")), {{ip(10, 8, 7, 0), 24}}).overlapsHome);
  // Nothing left of what the owner allowed.
  std::string text = with("10.8.0.0/24, 192.168.50.0/24", "192.168.0.0/16");
  text.replace(text.find("10.8.0.5/24"), 11, "10.8.0.5/32");
  TEST_ASSERT_TRUE(routesFor(parsed(text), kHome).overlapsHome);
}

// --- Following the connection ----------------------------------------------------------

void test_it_looks_the_server_up_then_waits_for_a_real_handshake() {
  LinkWatch w;
  w.start(1000);
  TEST_ASSERT_TRUE(w.tick(1000, false));  // look the server's name up
  w.resolved(1100, true);
  TEST_ASSERT_FALSE(w.tick(1200, false));
  TEST_ASSERT_EQUAL(Link::Connecting, w.link());
  TEST_ASSERT_FALSE(w.tick(2000, true));
  TEST_ASSERT_EQUAL(Link::Connected, w.link());
  TEST_ASSERT_EQUAL_STRING("", w.problem());
}

void test_without_a_handshake_it_says_so_and_keeps_trying() {
  LinkWatch w;
  w.start(0);
  int lookups = 0;
  for (uint32_t now = 0; now < 89000; now += 250) {
    if (w.tick(now, false)) {
      ++lookups;
      w.resolved(now, true);
    }
    TEST_ASSERT_EQUAL(Link::Connecting, w.link());
  }
  w.tick(90000, false);
  TEST_ASSERT_EQUAL(Link::Failed, w.link());
  TEST_ASSERT_EQUAL_STRING("no_handshake", w.problem());
  TEST_ASSERT_EQUAL(2, lookups);  // the address may have changed: again every minute
  for (uint32_t now = 90250; now < 200000; now += 250) {
    if (w.tick(now, false)) {
      ++lookups;
      w.resolved(now, true);
    }
  }
  TEST_ASSERT_EQUAL(4, lookups);
  TEST_ASSERT_EQUAL(Link::Failed, w.link());
  w.tick(200000, true);
  TEST_ASSERT_EQUAL(Link::Connected, w.link());
}

void test_a_name_that_isnt_found_is_looked_up_again_sooner() {
  LinkWatch w;
  w.start(0);
  TEST_ASSERT_TRUE(w.tick(0, false));
  w.resolved(100, false);
  TEST_ASSERT_EQUAL_STRING("server_not_found", w.problem());
  TEST_ASSERT_EQUAL(Link::Connecting, w.link());
  TEST_ASSERT_FALSE(w.tick(14000, false));
  TEST_ASSERT_TRUE(w.tick(15100, false));
  w.resolved(15100, true);
  TEST_ASSERT_EQUAL_STRING("", w.problem());
}

void test_a_lost_session_is_looked_up_again_after_a_short_grace() {
  LinkWatch w;
  w.start(0);
  w.tick(0, false);
  w.resolved(0, true);
  w.tick(1000, true);
  // Between two sessions: not a loss yet.
  TEST_ASSERT_FALSE(w.tick(2000, false));
  TEST_ASSERT_EQUAL(Link::Connected, w.link());
  TEST_ASSERT_FALSE(w.tick(11000, false));
  TEST_ASSERT_TRUE(w.tick(12000, false));
  TEST_ASSERT_EQUAL(Link::Connecting, w.link());
  w.resolved(12000, true);
  w.tick(13000, true);
  TEST_ASSERT_EQUAL(Link::Connected, w.link());
}

void test_the_milliseconds_counter_may_wrap() {
  LinkWatch w;
  w.start(0xfffffff0u);
  TEST_ASSERT_TRUE(w.tick(0xfffffff0u, false));
  w.resolved(0xfffffff0u, true);
  TEST_ASSERT_FALSE(w.tick(0x00000100u, false));
  TEST_ASSERT_EQUAL(Link::Connecting, w.link());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_a_usual_client_configuration_is_read);
  RUN_TEST(test_what_is_left_out_gets_a_default);
  RUN_TEST(test_spelling_comments_and_line_ends_dont_matter);
  RUN_TEST(test_the_keepalive_always_keeps_the_robot_reachable);
  RUN_TEST(test_each_mistake_has_its_own_error);
  RUN_TEST(test_at_most_eight_ranges);
  RUN_TEST(test_everything_allowed_needs_the_tunnels_network);
  RUN_TEST(test_the_saved_form_reads_back_the_same_and_fits);
  RUN_TEST(test_the_saved_form_keeps_everything_allowed);
  RUN_TEST(test_keys_decode_to_32_bytes);
  RUN_TEST(test_only_allowed_ips_go_through_the_tunnel);
  RUN_TEST(test_everything_means_the_tunnels_own_network_only);
  RUN_TEST(test_a_range_that_covers_the_home_network_is_left_out);
  RUN_TEST(test_a_tunnel_on_the_home_networks_addresses_is_refused);
  RUN_TEST(test_it_looks_the_server_up_then_waits_for_a_real_handshake);
  RUN_TEST(test_without_a_handshake_it_says_so_and_keeps_trying);
  RUN_TEST(test_a_name_that_isnt_found_is_looked_up_again_sooner);
  RUN_TEST(test_a_lost_session_is_looked_up_again_after_a_short_grace);
  RUN_TEST(test_the_milliseconds_counter_may_wrap);
  return UNITY_END();
}
