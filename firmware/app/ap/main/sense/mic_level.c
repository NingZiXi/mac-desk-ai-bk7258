// See mic_level.h. The samples are those of the wake word detector: raw microphone, 16 kHz, 40 ms at a time.
#include <math.h>
#include <string.h>
#include <os/os.h>
#include <components/log.h>

#include "bk_app_asr.h"
#include "mic_level.h"

#define HIST            16
#define FLOOR_START     40.0f       // dB, rms 100
#define FLOOR_UP        0.03f       // dB per 40 ms: the background is learnt within a minute ..
#define FLOOR_DOWN      0.5f        // .. and at once when it gets quieter
#define ABOVE_FLOOR     14.0f       // dB, below this it is still background
#define RANGE           28.0f       // dB from there to 1.0

static float s_hist[HIST];          // ring, s_n counts the values
static volatile uint32_t s_n;
static float s_floor = FLOOR_START;

static void _pcm(const int16_t *pcm, int count)
{
    int64_t sum = 0, sq = 0;

    if (count <= 0) {
        return;
    }
    for (int i = 0; i < count; i++) {
        sum += pcm[i];
        sq += (int32_t)pcm[i] * pcm[i];
    }
    float mean = (float)sum / count;
    float var = (float)sq / count - mean * mean;        // the microphone has a DC offset
    float db = 10 * log10f(var > 1 ? var : 1);

    s_floor += db > s_floor ? FLOOR_UP : (db - s_floor) * FLOOR_DOWN;
    float v = (db - s_floor - ABOVE_FLOOR) / RANGE;
    s_hist[s_n % HIST] = v < 0 ? 0 : v > 1 ? 1 : v;
    s_n++;
#if 0   // for tuning
    static float top;
    top = db > top ? db : top;
    if (s_n % 25 == 0) {
        BK_LOGI("mic", "MIC now %d max %d floor %d (0.1 dB) offset %d\n", (int)(db * 10), (int)(top * 10), (int)(s_floor * 10), (int)mean);
        top = 0;
    }
#endif
}

void mic_level_init(void)
{
    bk_app_asr_set_pcm_cb(_pcm);
}

uint32_t mic_level_get(float *level, int n)
{
    uint32_t end = s_n;

    for (int i = 0; i < n; i++) {
        level[i] = i < (int)end && i < HIST - 1 ? s_hist[(end - 1 - i) % HIST] : 0;
    }
    return end;
}
