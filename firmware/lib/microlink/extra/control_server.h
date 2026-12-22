#pragma once

// The coordination server microlink connects to: Tailscale's (plain port 80,
// microlink's default; Noise encrypts and authenticates inside), or the
// owner's own Headscale server (TLS with a verified certificate).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Reads the server's public key from its HTTP answer; false when not there.
typedef bool (*cwc_server_key_reader)(const char *answer, size_t length, uint8_t key[32]);

// Call before microlink_init(). `port` 0: Tailscale's server. Otherwise the
// owner's server (microlink_config_t.ctrl_host) on that port: the robot reads
// its public key over HTTPS with `reader` before the first login.
void cwc_microlink_control_server(uint16_t port, cwc_server_key_reader reader);

// Whether the owner's server gave its public key since the last
// cwc_microlink_control_server() (always true with Tailscale's server).
bool cwc_microlink_server_answered(void);

#ifdef __cplusplus
}
#endif
