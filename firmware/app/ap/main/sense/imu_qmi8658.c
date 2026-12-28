// See imu_qmi8658.h
#include <math.h>
#include <os/os.h>
#include <components/log.h>

#include "common.h"
#include "i2c_bus.h"
#include "imu_qmi8658.h"

#define TAG "imu"
#define LOGE(...) BK_LOGE(TAG, ##__VA_ARGS__)
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)

#define IMU_ADDR        0x6A        // measured; the note in the schematic says 0x6B
#define REG_WHO_AM_I    0x00        // 0x05
#define REG_CTRL1       0x02
#define REG_CTRL2       0x03
#define REG_CTRL5       0x06
#define REG_CTRL7       0x08
#define REG_AX_L        0x35
#define REG_RESET       0x60
#define LSB_PER_G       4096.0f     // range 8 g

#define SHAKE_G         0.7f        // a push this strong, without gravity
#define SHAKE_TURNS     4           // changes of direction ..
#define SHAKE_GAP_MS    400         // .. that follow each other this fast

#define TILT_SIGN       1           // -1 if the water runs uphill
#define UPRIGHT_G       0.35f       // less gravity than this along the board: it lies flat, there is no side
#define PUSH_G          0.06f       // noise
#define PUSH_RANGE      0.8f

volatile uint32_t imu_fake_until;
bool imu_log;
static bool s_ready;
static float s_tilt, s_push;

static bk_err_t _reg(uint8_t reg, uint8_t *data, uint32_t len, bool write)
{
    return i2c_bus_reg(IMU_ADDR, reg, data, len, write);
}

static bk_err_t _write(uint8_t reg, uint8_t v)
{
    return _reg(reg, &v, 1, true);
}

int imu_init(void)
{
    uint8_t id = 0;

    _write(REG_RESET, 0xB0);
    for (int i = 0; i < 20 && id != 0x05; i++) {
        rtos_delay_milliseconds(10);
        _reg(REG_WHO_AM_I, &id, 1, false);
    }
    if (id != 0x05) {
        LOGE("QMI8658 not found, id %02x\n", id);
        return BK_FAIL;
    }
    _write(REG_CTRL1, 0x40);            // address counts up, low byte first
    _write(REG_CTRL2, 0x26);            // 8 g, 125 Hz
    _write(REG_CTRL5, 0x07);            // low pass at 17 Hz
    s_ready = _write(REG_CTRL7, 0x01) == BK_OK;     // accelerometer only
    LOGI("QMI8658 ok\n");
    return s_ready ? BK_OK : BK_FAIL;
}

// Shaking = strong pushes in alternating directions. A knock on the desk, picking the device up or
// putting it down gives one or two of them.
bool imu_detect_shake(const float a[3], uint32_t now)
{
    static float rest[3], push[3];
    static uint32_t at;
    static int turns = -1;              // -1: no push yet
    float d[3], len = 0, dot = 0;

    for (int i = 0; i < 3; i++) {
        d[i] = a[i] - rest[i];
        rest[i] += d[i] * .08f;         // follows gravity
        len += d[i] * d[i];
        dot += d[i] * push[i];
    }
    if (turns >= 0 && now - at > SHAKE_GAP_MS) {
        turns = -1;
    }
    if (len < SHAKE_G * SHAKE_G || (turns >= 0 && dot > 0)) {
        return false;
    }
    turns++;
    at = now;
    for (int i = 0; i < 3; i++) {
        push[i] = d[i];
    }
    if (turns < SHAKE_TURNS) {
        return false;
    }
    turns = -1;
    return true;
}

// The angle between gravity now and gravity as it has been for a while, both along the board. This way it does
// not matter how the sensor is turned on the board, only from which side one looks at it.
static void _motion(const float a[3])
{
    static float slow[3], usual[2];
    static bool first = true;
    float d = 0;

    for (int i = 0; i < 3; i++) {
        slow[i] = first ? a[i] : slow[i] + (a[i] - slow[i]) * .2f;
        d += (a[i] - slow[i]) * (a[i] - slow[i]);
    }
    for (int i = 0; i < 2; i++) {
        usual[i] = first ? a[i] : usual[i] + (a[i] - usual[i]) * .002f;    // 20 s
    }
    first = false;
    float g = sqrtf(slow[0] * slow[0] + slow[1] * slow[1]), u = sqrtf(usual[0] * usual[0] + usual[1] * usual[1]);
    float t = g < UPRIGHT_G || u < UPRIGHT_G ? 0 : TILT_SIGN * (usual[0] * slow[1] - usual[1] * slow[0]) / (g * u);
    s_tilt = t < -1 ? -1 : t > 1 ? 1 : t;
    float p = (sqrtf(d) - PUSH_G) / PUSH_RANGE;
    s_push = p < 0 ? 0 : p > 1 ? 1 : p;
}

float imu_tilt(void)
{
    return s_tilt;
}

float imu_push(void)
{
    return s_push;
}

bool imu_shaken(uint32_t now)
{
    uint8_t b[6];
    float a[3];

    if (!s_ready || _reg(REG_AX_L, b, sizeof(b), false) != BK_OK) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        a[i] = (int16_t)(b[2 * i + 1] << 8 | b[2 * i]) / LSB_PER_G;
    }
    if ((int32_t)(imu_fake_until - now) > 0) {
        a[0] += 1.5f * sinf(now * .025f);           // 4 Hz
    }
    if (imu_log) {
        LOGI("IMU %d %d %d mg\n", (int)(a[0] * 1000), (int)(a[1] * 1000), (int)(a[2] * 1000));
        imu_log = false;
    }
    _motion(a);
    static uint32_t start;
    start = start ? start : now;
    return imu_detect_shake(a, now) && now - start > 2000;      // the filter needs a moment
}
