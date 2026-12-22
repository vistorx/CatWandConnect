#pragma once

// The control connection of the owner's own server (Headscale), force-included
// after microlink_kconfig.h. microlink picks the transport at build time: TLS
// on port 443, or plain port 80. The robot needs both: Tailscale's server on
// port 80 as before, and an own server over TLS on the port the owner gives.
// CONFIG_ML_CTRL_TLS turns the TLS calls of ml_coord.c on, extra/control_server.c
// answers them for both cases, and ml_coord.c's lookup of its server goes
// through cwc_ml_getaddrinfo(), which puts the right port in.

#define CONFIG_ML_CTRL_TLS 1
#define CONFIG_ML_CTRL_TLS_VERIFY_CERT 1

// Included first, so that only microlink's calls are renamed, not lwIP's own
// declaration.
#include <lwip/netdb.h>

int cwc_ml_getaddrinfo(const char *host, const char *service, const struct addrinfo *hints, struct addrinfo **result);
#define getaddrinfo cwc_ml_getaddrinfo
