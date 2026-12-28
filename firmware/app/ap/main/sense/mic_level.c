// See mic_level.h. The samples are those of the wake word detector: after echo cancelling and noise suppression, 16 kHz, 40 ms at a time.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <os/os.h>
#include <os/mem.h>
#include <components/log.h>

#include "bk_app_asr.h"
#include "bk_app_audio.h"
#include "mic_level.h"

#define HIST            16
#define FLOOR_START     40.0f       // dB, rms 100
#define FLOOR_UP        0.03f       // dB per 40 ms: the background is learnt within a minute ..
#define FLOOR_DOWN      0.5f        // .. and at once when it gets quieter
#define ABOVE_FLOOR     14.0f       // dB, below this it is still background
#define RANGE           28.0f       // dB from there to 1.0

volatile int mic_log_s;
static float s_hist[HIST];          // ring, s_n counts the values
static volatile uint32_t s_n;
static float s_floor = FLOOR_START;

#define REC_SAMPLES     (16000 * 3)       // twice 5 s is more memory than there is, and asking for it asserts
#define REC_LINE        40
static int16_t *volatile s_rec;
static volatile int s_rec_n;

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
    if (s_rec) {
        for (int i = 0; i < count && s_rec_n < REC_SAMPLES; i++) {
            s_rec[s_rec_n++] = pcm[i];
        }
    }
    float mean = (float)sum / count;
    float var = (float)sq / count - mean * mean;        // the microphone has a DC offset
    float db = 10 * log10f(var > 1 ? var : 1);

    s_floor += db > s_floor ? FLOOR_UP : (db - s_floor) * FLOOR_DOWN;
    float v = (db - s_floor - ABOVE_FLOOR) / RANGE;
    s_hist[s_n % HIST] = v < 0 ? 0 : v > 1 ? 1 : v;
    s_n++;
    if (mic_log_s) {        // once a second
        static float top, bottom, sum_db;
        static int peak, n;
        if (!n) {
            top = bottom = db;
            sum_db = peak = 0;
        }
        for (int i = 0; i < count; i++) {
            int x = abs(pcm[i] - (int)mean);
            peak = x > peak ? x : peak;
        }
        top = db > top ? db : top;
        bottom = db < bottom ? db : bottom;
        sum_db += db;
        if (++n == 25) {
            BK_LOGI("mic", "MIC min %d avg %d max %d (0.1 dB) peak %d offset %d\n", (int)(bottom * 10), (int)(sum_db / n * 10),
                    (int)(top * 10), peak, (int)mean);
            n = 0;
            mic_log_s--;
        }
    }
}

static int16_t *volatile s_raw;
static volatile int s_raw_n;

static void _raw(const int16_t *pcm, int count)
{
    for (int i = 0; i < count && s_raw && s_raw_n < REC_SAMPLES; i++) {
        s_raw[s_raw_n++] = pcm[i];
    }
}

static void _print(const char *name, const int16_t *rec, int count)
{
    static const char hex[] = "0123456789abcdef";
    char line[REC_LINE * 4 + 1];

    for (int i = 0; i + REC_LINE <= count; i += REC_LINE) {
        for (int k = 0; k < REC_LINE; k++) {
            uint16_t v = rec[i + k];
            for (int d = 0; d < 4; d++) {
                line[k * 4 + d] = hex[v >> (12 - 4 * d) & 15];
            }
        }
        line[REC_LINE * 4] = 0;
        BK_LOGI("mic", "%s %d %s\n", name, i / REC_LINE, line);
        rtos_delay_milliseconds(20);
    }
}

// Records 3 s and writes them to the serial port as hex, which takes 55 s (scripts/mic_dump.py reads them): PCM is
// what the server and the wake word detector get, RAW comes straight from the microphone.
void mic_level_dump(void)
{
    int16_t *rec = psram_malloc(REC_SAMPLES * 4);

    if (!rec) {
        return;
    }
    s_rec_n = s_raw_n = 0;
    BK_LOGI("mic", "PCM record\n");
    s_raw = rec + REC_SAMPLES;
    s_rec = rec;
    bk_app_audio_set_raw_cb(_raw);
    for (int i = 0; i < 80 && (s_rec_n < REC_SAMPLES || s_raw_n < REC_SAMPLES); i++) {
        rtos_delay_milliseconds(100);
    }
    BK_LOGI("mic", "PCM done %d %d\n", s_rec_n, s_raw_n);
    bk_app_audio_set_raw_cb(NULL);
    rtos_delay_milliseconds(50);        // they may still be writing
    _print("PCM", rec, s_rec_n);
    _print("RAW", rec + REC_SAMPLES, s_raw_n);
    BK_LOGI("mic", "PCM end\n");
    s_rec = s_raw = NULL;
    rtos_delay_milliseconds(50);
    psram_free(rec);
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
