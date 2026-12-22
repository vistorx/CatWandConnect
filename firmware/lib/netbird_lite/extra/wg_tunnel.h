#pragma once

// A plain WireGuard tunnel to one server over UDP, on netbird_lite's copy of
// wireguard-lwip (the WireGuard provider of Remote access, docs/adr/0015).
// NetBird itself uses that copy without a socket, through its relay.
//
// One tunnel at a time. Call from one task, never from lwIP's.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CWC_WG_MAX_RANGES 8

typedef struct {
    uint32_t address;  // host byte order
    uint8_t prefix;
} cwc_wg_range_t;

typedef struct {
    const char *private_key;       // base64
    const char *public_key;        // the server's, base64
    const uint8_t *preshared_key;  // 32 bytes, or NULL
    uint32_t address;              // the robot's in the tunnel, host byte order
    uint8_t prefix;
    uint16_t mtu;
    uint16_t listen_port;  // not 0
    uint16_t keepalive;    // seconds
    const cwc_wg_range_t *allowed;
    size_t allowed_count;  // CWC_WG_MAX_RANGES at most
} cwc_wg_config_t;

// Opens the interface; nothing is sent before cwc_wg_connect(). Copies what it
// needs. False when out of memory or the port is taken.
bool cwc_wg_open(const cwc_wg_config_t *config);

// Sends to the server at `ip` (host byte order) from now on, through the Wi-Fi
// interface only: never through a tunnel. False when there is none.
bool cwc_wg_connect(uint32_t ip, uint16_t port);

// Whether a handshake with the server succeeded less than 3 minutes ago, the
// life of a WireGuard session.
bool cwc_wg_up(void);

// Closes the interface and its connections, and erases the keys.
void cwc_wg_close(void);

// The least stack lwIP's task ever had left, in bytes (handshakes run there).
size_t cwc_wg_stack_left(void);

#ifdef __cplusplus
}
#endif
