#pragma once

// netbird_lite's build options. Its Kconfig only runs in an ESP-IDF CMake
// build; Arduino-ESP32 ships ESP-IDF precompiled, so the values are set here
// and force-included in every netbird_lite source (library.json). Remote
// access only runs on boards with PSRAM (#284): allocations above 4 KB go
// there.

// The built-in HTTP/2 client (nbl_h2_lite.c), not the nghttp2 one.
#define CONFIG_NBL_H2_LITE 1
// Devices of the NetBird network the robot keeps: the client's maximum.
#define CONFIG_NBL_MAX_PEERS 8
#define CONFIG_NBL_MAX_RULES 32
// Inbound traffic follows the owner's NetBird access policies.
#define CONFIG_NBL_ACL_ENFORCE 1
#define CONFIG_NBL_CT_ENTRIES 16
#define CONFIG_NBL_MTU 1280
// TLS and WireGuard need the real time, and the robot has no clock of its own
// (ADR 0013): while NetBird is on and the time is not set, the client asks an
// NTP server (ADR 0015). The Robot clock still only comes from the browser
// and Home Assistant.
#define CONFIG_NBL_SNTP 1
#define CONFIG_NBL_SNTP_SERVER "pool.ntp.org"
// The robot is on Wi-Fi when the key is generated, so the RNG is true random.
#define CONFIG_NBL_KEYGEN_ENTROPY_SOURCE 0
#define CONFIG_NBL_CTRL_STACK 10240
#define CONFIG_NBL_RELAY_STACK 6144
