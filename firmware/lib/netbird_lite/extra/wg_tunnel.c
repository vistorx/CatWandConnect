#include "wg_tunnel.h"

// Built from here, not on its own (library.json): closing the tunnel needs its
// static timer function.
#include "../upstream/vendor/wireguard-lwip/wireguardif.c"

#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/prot/ip4.h"
#include "lwip/tcpip.h"

_Static_assert(WIREGUARD_MAX_SRC_IPS >= CWC_WG_MAX_RANGES, "library.json sets WIREGUARD_MAX_SRC_IPS");

static struct netif s_netif;
static bool s_open;
static u8_t s_peer;
static netif_output_fn s_output;  // wireguardif_output()

// ---- In lwIP's task ----

static bool own_address(const ip4_addr_t *address) {
    return ip4_addr_get_u32(address) == ip4_addr_get_u32(netif_ip4_addr(&s_netif));
}

// Only what is for the robot itself comes in. ESP-IDF's lwIP forwards packets
// between interfaces: without this, the tunnel would open the home network.
static err_t tunnel_input(struct pbuf *p, struct netif *netif) {
    struct ip_hdr header;
    if (pbuf_copy_partial(p, &header, sizeof(header), 0) == sizeof(header) && IPH_V(&header) == 4) {
        ip4_addr_t to;
        ip4_addr_copy(to, header.dest);
        if (own_address(&to)) return ip_input(p, netif);
    }
    pbuf_free(p);
    return ERR_OK;
}

// And only what the robot itself sends goes out.
static err_t tunnel_output(struct netif *netif, struct pbuf *p, const ip4_addr_t *to) {
    struct ip_hdr header;
    if (pbuf_copy_partial(p, &header, sizeof(header), 0) != sizeof(header)) return ERR_VAL;
    ip4_addr_t from;
    ip4_addr_copy(from, header.src);
    return own_address(&from) ? s_output(netif, p, to) : ERR_RTE;
}

static ip_addr_t address_of(uint32_t host_order) {
    ip4_addr_t ip4;
    ip4_addr_set_u32(&ip4, lwip_htonl(host_order));
    ip_addr_t address;
    ip_addr_copy_from_ip4(address, ip4);
    return address;
}

static uint32_t mask_of(uint8_t prefix) { return prefix == 0 ? 0 : 0xffffffffu << (32 - prefix); }

static void close_in_tcpip(void *arg) {
    (void)arg;
    if (!s_open) return;
    s_open = false;
    struct wireguard_device *device = (struct wireguard_device *)s_netif.state;
    // Aborts the connections to the tunnel address, which still sends.
    netif_remove(&s_netif);
    sys_untimeout(wireguardif_tmr, device);
    if (device->udp_pcb) udp_remove(device->udp_pcb);
    struct pbuf *looped = s_netif.loop_first;
    s_netif.loop_first = s_netif.loop_last = NULL;
    if (looped) pbuf_free(looped);
    s_netif.state = NULL;
    crypto_zero(device, sizeof(*device));
    mem_free(device);
}

typedef struct {
    const cwc_wg_config_t *config;
    bool ok;
} open_arg_t;

static void open_in_tcpip(void *arg) {
    open_arg_t *a = arg;
    const cwc_wg_config_t *c = a->config;
    close_in_tcpip(NULL);

    struct wireguardif_init_data init = {.private_key = c->private_key, .listen_port = c->listen_port, .bind_netif = NULL};
    memset(&s_netif, 0, sizeof(s_netif));
    // Without an address, set below: as nbl_wg.c does, so that ESP-IDF isn't
    // told about an interface that isn't its own.
    if (!netif_add_noaddr(&s_netif, &init, wireguardif_init, tunnel_input)) return;
    s_open = true;
    s_output = s_netif.output;
    s_netif.output = tunnel_output;
    s_netif.mtu = c->mtu;

    struct wireguardif_peer peer;
    wireguardif_peer_init(&peer);
    peer.public_key = c->public_key;
    peer.preshared_key = c->preshared_key;
    peer.keep_alive = c->keepalive;
    peer.allowed_ip = address_of(c->allowed[0].address);
    peer.allowed_mask = address_of(mask_of(c->allowed[0].prefix));
    if (wireguardif_add_peer(&s_netif, &peer, &s_peer) != ERR_OK || s_peer == WIREGUARDIF_INVALID_INDEX) {
        close_in_tcpip(NULL);
        return;
    }
    struct wireguard_device *device = (struct wireguard_device *)s_netif.state;
    for (size_t i = 1; i < c->allowed_count; i++) {
        peer_add_ip(&device->peers[s_peer], address_of(c->allowed[i].address), address_of(mask_of(c->allowed[i].prefix)));
    }

    s_netif.ip_addr = address_of(c->address);
    s_netif.netmask = address_of(mask_of(c->prefix));
    netif_set_up(&s_netif);
    // Up with or without a session: lwIP would otherwise send what is for the
    // tunnel over the Wi-Fi, in clear.
    netif_set_link_up(&s_netif);
    a->ok = true;
}

typedef struct {
    struct netif *wifi;
    uint32_t ip;
    uint16_t port;
    bool ok;
} connect_arg_t;

static void connect_in_tcpip(void *arg) {
    connect_arg_t *a = arg;
    if (!s_open) return;
    struct wireguard_device *device = (struct wireguard_device *)s_netif.state;
    udp_bind_netif(device->udp_pcb, a->wifi);
    const ip_addr_t ip = address_of(a->ip);
    a->ok = wireguardif_update_endpoint(&s_netif, s_peer, &ip, a->port) == ERR_OK &&
            wireguardif_connect(&s_netif, s_peer) == ERR_OK;
}

// Not wireguardif_peer_is_up(): it still counts the session before the last
// one, which nothing ends when the server is gone.
static void up_in_tcpip(void *arg) {
    if (!s_open) return;
    const struct wireguard_keypair *session = &((struct wireguard_device *)s_netif.state)->peers[s_peer].curr_keypair;
    *(bool *)arg = session->valid && !wireguard_expired(session->keypair_millis, REJECT_AFTER_TIME);
}

static void stack_in_tcpip(void *arg) { *(size_t *)arg = uxTaskGetStackHighWaterMark(NULL); }

// ---- From the caller's task ----

bool cwc_wg_open(const cwc_wg_config_t *config) {
    if (config->allowed_count == 0 || config->allowed_count > CWC_WG_MAX_RANGES || config->listen_port == 0) return false;
    open_arg_t a = {config, false};
    return tcpip_callback_wait(open_in_tcpip, &a) == ERR_OK && a.ok;
}

bool cwc_wg_connect(uint32_t ip, uint16_t port) {
    esp_netif_t *station = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    connect_arg_t a = {station ? esp_netif_get_netif_impl(station) : NULL, ip, port, false};
    if (!a.wifi) return false;
    return tcpip_callback_wait(connect_in_tcpip, &a) == ERR_OK && a.ok;
}

bool cwc_wg_up(void) {
    bool up = false;
    return tcpip_callback_wait(up_in_tcpip, &up) == ERR_OK && up;
}

void cwc_wg_close(void) { tcpip_callback_wait(close_in_tcpip, NULL); }

size_t cwc_wg_stack_left(void) {
    size_t left = 0;
    tcpip_callback_wait(stack_in_tcpip, &left);
    return left;
}
