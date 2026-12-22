#include "control_server.h"

#include <stdio.h>
#include <string.h>

// microlink's TLS transport, under other names: the functions below decide
// when it is used. Built from here, not on its own (library.json).
#define ml_coord_tls_handshake upstream_tls_handshake
#define ml_coord_tls_send upstream_tls_send
#define ml_coord_tls_recv upstream_tls_recv
#define ml_coord_tls_pending upstream_tls_pending
#define ml_coord_tls_free upstream_tls_free
#include "../upstream/src/ml_coord_tls.c"
#undef ml_coord_tls_handshake
#undef ml_coord_tls_send
#undef ml_coord_tls_recv
#undef ml_coord_tls_pending
#undef ml_coord_tls_free
#undef getaddrinfo

int ml_coord_tls_handshake(microlink_t *ml, const char *hostname);
int ml_coord_tls_send(microlink_t *ml, const uint8_t *data, size_t len);
int ml_coord_tls_recv(microlink_t *ml, uint8_t *buf, size_t len);
size_t ml_coord_tls_pending(microlink_t *ml);
void ml_coord_tls_free(microlink_t *ml);

#define KEY_ANSWER_MAX 2048
#define KEY_TIMEOUT_MS 10000

static uint16_t s_port;  // the owner's server, 0 = Tailscale's
static cwc_server_key_reader s_reader;
static volatile bool s_answered = true;

void cwc_microlink_control_server(uint16_t port, cwc_server_key_reader reader) {
    s_port = port;
    s_reader = reader;
    s_answered = port == 0;
}

bool cwc_microlink_server_answered(void) { return s_answered; }

// ml_coord.c asks for port "443" (CONFIG_ML_CTRL_TLS): the port that goes with
// the server instead. The relay's lookups come from another task.
int cwc_ml_getaddrinfo(const char *host, const char *service, const struct addrinfo *hints, struct addrinfo **result) {
    char port[6];
    if (service && strcmp(service, "443") == 0 && strcmp(pcTaskGetName(NULL), "ml_coord") == 0) {
        snprintf(port, sizeof(port), "%u", s_port ? s_port : 80u);
        service = port;
    }
    return getaddrinfo(host, service, hints, result);
}

// GET /key: the public key the Noise handshake authenticates the server with.
static bool read_server_key(microlink_t *ml, const char *hostname) {
    char request[192];
    int length = snprintf(request, sizeof(request),
                          "GET /key?v=%d HTTP/1.1\r\nHost: %s:%u\r\nAccept: application/json\r\nConnection: close\r\n\r\n",
                          ML_CTRL_PROTOCOL_VER, hostname, s_port);
    if (length <= 0 || length >= (int)sizeof(request)) return false;
    if (upstream_tls_send(ml, (const uint8_t *)request, (size_t)length) < 0) return false;

    char *answer = ml_psram_malloc(KEY_ANSWER_MAX + 1);
    if (!answer) return false;
    size_t have = 0;
    bool found = false;
    const uint64_t start = ml_get_time_ms();
    while (!found && have < KEY_ANSWER_MAX && ml_get_time_ms() - start < KEY_TIMEOUT_MS && !ml_shutdown_requested(ml)) {
        int n = upstream_tls_recv(ml, (uint8_t *)answer + have, KEY_ANSWER_MAX - have);
        if (n < 0 && errno == EAGAIN) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if (n <= 0) break;
        have += (size_t)n;
        answer[have] = '\0';
        found = s_reader && s_reader(answer, have, ml->ctrl_noise_pubkey);
    }
    free(answer);
    return found;
}

int ml_coord_tls_handshake(microlink_t *ml, const char *hostname) {
    if (s_port == 0) return 0;
    if (upstream_tls_handshake(ml, hostname) < 0) return -1;
    if (ml->ctrl_noise_pubkey_set) return 0;

    const bool found = read_server_key(ml, hostname);
    upstream_tls_free(ml);
    if (found) {
        ml->ctrl_noise_pubkey_set = true;
        s_answered = true;
        ESP_LOGI(TAG, "Server key read, connecting again to log in");
    } else {
        ESP_LOGE(TAG, "%s gave no server key: is it a Headscale server?", hostname);
    }
    // That connection is used up. microlink opens a new one after a second and
    // logs in on it, now that it knows the key.
    return -1;
}

int ml_coord_tls_send(microlink_t *ml, const uint8_t *data, size_t len) {
    if (s_port != 0) return upstream_tls_send(ml, data, len);
    size_t sent = 0;
    while (sent < len) {
        int n = ml_send(ml->coord_sock, data + sent, len - sent, 0);
        if (n <= 0) return -1;
        sent += (size_t)n;
    }
    return (int)len;
}

int ml_coord_tls_recv(microlink_t *ml, uint8_t *buf, size_t len) {
    return s_port != 0 ? upstream_tls_recv(ml, buf, len) : ml_recv(ml->coord_sock, buf, len, 0);
}

size_t ml_coord_tls_pending(microlink_t *ml) { return s_port != 0 ? upstream_tls_pending(ml) : 0; }

void ml_coord_tls_free(microlink_t *ml) {
    if (s_port != 0) upstream_tls_free(ml);
}
