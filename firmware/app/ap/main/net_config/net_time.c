// See net_time.h
#include <string.h>
#include <os/os.h>
#include <components/log.h>
#include <driver/aon_rtc.h>
#include "lwip/sockets.h"
#include "lwip/netdb.h"

#include "common.h"
#include "app_ui.h"
#include "net_time.h"

#define TAG "time"
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)
#define LOGE(...) BK_LOGE(TAG, ##__VA_ARGS__)

#define AGAIN_MS        3600000
#define RETRY_MS        30000
#define ANSWER_MS       2000
#define SINCE_1900      2208988800LL    // seconds from 1900 to 1970

static beken_semaphore_t s_now;

static uint32_t _u32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}

static int64_t _ask(const char *server, int *trip)      // ms since 1970, 0 = no answer
{
    struct addrinfo hint = {.ai_family = AF_INET, .ai_socktype = SOCK_DGRAM}, *to = NULL;
    uint8_t b[48] = {0x23};                             // version 4, client
    int64_t ms = 0;

    if (getaddrinfo(server, "123", &hint, &to) != 0 || !to) {
        return 0;
    }
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s >= 0) {
        struct timeval wait = {.tv_sec = ANSWER_MS / 1000};
        uint32_t mark = rtos_get_time() ^ 0x5A17C3E1;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
        memcpy(b + 40, &mark, 4);                       // comes back in the answer
        uint64_t t0 = bk_aon_rtc_get_us();
        if (connect(s, to->ai_addr, to->ai_addrlen) == 0 && send(s, b, sizeof(b), 0) == sizeof(b) &&
            recv(s, b, sizeof(b), 0) == sizeof(b) && (b[0] & 7) == 4 && b[1] >= 1 && b[1] < 16 && memcmp(b + 24, &mark, 4) == 0) {
            *trip = (int)((bk_aon_rtc_get_us() - t0) / 1000);
            ms = ((int64_t)_u32(b + 40) - SINCE_1900) * 1000 + ((uint64_t)_u32(b + 44) * 1000 >> 32) + *trip / 2;
        }
        close(s);
    }
    freeaddrinfo(to);
    return ms;
}

static void _task(beken_thread_arg_t arg)
{
    static const char *const server[] = {"ntp.aliyun.com", "ntp.tencent.com", "cn.pool.ntp.org"};

    for (;;) {
        bool ok = false;
        for (size_t i = 0; i < sizeof(server) / sizeof(server[0]) && !ok; i++) {
            int trip = 0;
            int64_t ms = _ask(server[i], &trip);
            ok = ms && app_ui_set_time(ms);
            if (ok) {
                LOGI("set from %s, %u s, round trip %d ms\n", server[i], (uint32_t)(ms / 1000), trip);
            }
        }
        if (!ok) {
            LOGE("no time server answers\n");
        }
        rtos_get_semaphore(&s_now, ok ? AGAIN_MS : RETRY_MS);
    }
}

void net_time_sync(void)
{
    if (s_now) {
        rtos_set_semaphore(&s_now);
        return;
    }
    if (rtos_init_semaphore(&s_now, 1) != BK_OK ||
        rtos_create_thread(NULL, BEKEN_DEFAULT_WORKER_PRIORITY, "net_time", _task, 4096, NULL) != BK_OK) {
        LOGE("no task\n");
    }
}
