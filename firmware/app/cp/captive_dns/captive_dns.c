// The name server of the setup hot spot: every name leads to the board, so the phone finds the setup page by itself.
#include <string.h>
#include "lwip/udp.h"
#include "lwip/ip.h"
#include "lwip/netif.h"
#include "lwip/tcpip.h"
#include "components/log.h"
#include "captive_dns.h"
#include "dns_reply.h"

#define TAG "dns"
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)
#define LOGE(...) BK_LOGE(TAG, ##__VA_ARGS__)

// The address server of the SDK listens on this port too and refuses every name. lwIP prefers the one that is bound
// to the address asked, so [0] is; [1] is for any other address (ap_cmd env page, on the home network).
static struct udp_pcb *s_pcb[2];
static int s_asked;

static void _ask(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *addr, u16_t port)
{
    static uint8_t q[512], out[300];        // only used by the lwIP task
    int len = pbuf_copy_partial(p, q, sizeof(q), 0);
    const ip4_addr_t *me = netif_ip4_addr(ip_current_netif());
    int n = dns_reply(q, len, (const uint8_t *)&me->addr, out, sizeof(out));

    pbuf_free(p);
    if (n == 0) return;
    if (s_asked++ == 0) LOGI("first question from a phone\n");
    p = pbuf_alloc(PBUF_TRANSPORT, n, PBUF_RAM);
    if (!p) return;
    pbuf_take(p, out, n);
    udp_sendto(pcb, p, addr, port);
    pbuf_free(p);
}

static void _close(void)
{
    for (int i = 0; i < 2; i++) {
        if (s_pcb[i]) udp_remove(s_pcb[i]);
        s_pcb[i] = NULL;
    }
}

static int _open(void)
{
    ip_addr_t setup;

    if (s_pcb[0]) return 0;
    s_asked = 0;
    ipaddr_aton("192.168.188.1", &setup);
    for (int i = 0; i < 2; i++) {
        s_pcb[i] = udp_new();
        if (!s_pcb[i]) break;
        ip_set_option(s_pcb[i], SOF_REUSEADDR);
        if (udp_bind(s_pcb[i], i ? IP_ADDR_ANY : &setup, 53) != ERR_OK) break;
        udp_recv(s_pcb[i], _ask, NULL);
        if (i == 1) {
            LOGI("name server is up\n");
            return 0;
        }
    }
    LOGE("no name server\n");
    _close();
    return -1;
}

int captive_dns_init(void)
{
    LOCK_TCPIP_CORE();
    int ret = _open();
    UNLOCK_TCPIP_CORE();
    return ret;
}

int captive_dns_deinit(void)
{
    LOCK_TCPIP_CORE();
    _close();
    UNLOCK_TCPIP_CORE();
    return 0;
}
