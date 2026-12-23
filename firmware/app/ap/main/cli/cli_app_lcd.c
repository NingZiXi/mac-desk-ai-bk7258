// Bring-up test for the CO5300 AMOLED panel (no LVGL).
//   ap_cmd lcd open            power on, init the panel, show red
//   ap_cmd lcd red|green|blue|white|black|bars
//   ap_cmd lcd speed           transfer speed from PSRAM / SRAM
//   ap_cmd lcd close           panel off, power off
//   ap_cmd lcd face <name> [n]    show one picture of the face skin (names: face_draw.h, auto = all dreams),
//                              stopped at step n if given; logs the frame rate. "none" = back to normal
//   ap_cmd lcd emo <emotion>     as if the server had sent this emotion
//   ap_cmd lcd say <text>      as if the server had sent this answer (no spaces)
//   ap_cmd lcd touch x y [dx ms] a finger on the screen, for tests
//   ap_cmd lcd shake            as if the device were shaken for 1.5 s
//   ap_cmd lcd sense            battery and acceleration
//   ap_cmd lcd cells            print the frame buffer on the grid of the face skin
//   ap_cmd lcd skin face|mac|text        kept over power-off
#include <os/os.h>
#include <os/mem.h>
#include <os/str.h>
#include <components/log.h>
#include "cli.h"
#include <driver/gpio.h>
#include "gpio_driver.h"
#include <driver/pwr_clk.h>
#include "components/bk_display.h"
#include <driver/lcd_qspi.h>
#include <soc/soc.h>
#include <driver/i2c.h>
#include <driver/dma.h>
#include <driver/aon_rtc.h>
#include "bk_misc.h"
#include "frame_buffer.h"
#include <components/avdk_utils/avdk_error.h>

#include "common.h"
#include "lcd_qspi_co5300.h"
#include "cli_app_global.h"
#if CONFIG_LCD
#include "display_module.h"
#include "system_manager.h"
#include "app_ui_face.h"
#include "mac_draw.h"
#include "imu_qmi8658.h"
#if CONFIG_PROTOCOL_IOT_MCP
#include "mcp_server.h"
#include <stdlib.h>
#include <string.h>
#endif
#include "battery.h"
#include "touch_cst820.h"
#include "app_ui.h"
#include "lvgl.h"
#include "lv_vendor.h"
#endif

#define TAG "lcd_cli"
#define LOGI(...) BK_LOGI(TAG, ##__VA_ARGS__)
#define LOGE(...) BK_LOGE(TAG, ##__VA_ARGS__)

#define LCD_QSPI_ID     1           // P2 CLK, P3 CS, P4..P7 IO0..IO3 = QSPI1
#define LCD_RST_GPIO    GPIO_8

static bk_display_ctlr_handle_t s_lcd = NULL;
static frame_buffer_t *s_frame = NULL;

static avdk_err_t _frame_free_cb(void *frame)
{
    return AVDK_ERR_OK;
}

static void _fill(uint16_t color)
{
    for (uint32_t i = 0; i < s_frame->size; i += 2) {
        s_frame->frame[i] = color >> 8;
        s_frame->frame[i + 1] = color & 0xFF;
    }
}

// 8 vertical bars: white, yellow, cyan, green, magenta, red, blue, black
static void _fill_bars(void)
{
    static const uint16_t bars[8] = {0xFFFF, 0xFFE0, 0x07FF, 0x07E0, 0xF81F, 0xF800, 0x001F, 0x0000};
    uint32_t w = s_frame->width, h = s_frame->height;
    for (uint32_t y = 0; y < h; y++) {
        uint8_t *row = s_frame->frame + y * w * 2;
        for (uint32_t x = 0; x < w; x++) {
            uint16_t c = bars[x * 8 / w];
            row[x * 2] = c >> 8;
            row[x * 2 + 1] = c & 0xFF;
        }
    }
}

static avdk_err_t _lcd_open(void)
{
    avdk_err_t ret;
    bk_display_qspi_ctlr_config_t cfg = {
        .lcd_device = &lcd_device_co5300,
        .qspi_id = LCD_QSPI_ID,
        .reset_pin = LCD_RST_GPIO,
        .te_pin = 0,
    };

#if CONFIG_LCD
    if (display_module_instance()->isDispReady()) {
        LOGI("closing the UI, reboot to get it back\n");
        display_module_instance()->super.deinit();
        rtos_delay_milliseconds(1000);
    }
#endif
    if (s_lcd) {
        return AVDK_ERR_OK;
    }

    // panel supply on (load switch), let it settle before reset
    gpio_dev_unmap(LCD_PWR_EN_GPIO);
    bk_gpio_enable_output(LCD_PWR_EN_GPIO);
    bk_gpio_set_output_high(LCD_PWR_EN_GPIO);
    rtos_delay_milliseconds(20);

    bk_pm_module_vote_psram_ctrl(PM_POWER_PSRAM_MODULE_NAME_LVGL_CODE_RUN, PM_POWER_MODULE_STATE_ON);

    ret = bk_display_qspi_new(&s_lcd, &cfg);
    if (ret != AVDK_ERR_OK) {
        LOGE("bk_display_qspi_new failed %d\n", ret);
        s_lcd = NULL;
        return ret;
    }
    ret = bk_display_open(s_lcd);
    if (ret != AVDK_ERR_OK) {
        LOGE("bk_display_open failed %d\n", ret);
        bk_display_delete(s_lcd);
        s_lcd = NULL;
        return ret;
    }

    s_frame = frame_buffer_display_malloc(CO5300_WIDTH * CO5300_HEIGHT * 2);
    if (!s_frame) {
        LOGE("frame malloc failed\n");
        return AVDK_ERR_NOMEM;
    }
    s_frame->fmt = PIXEL_FMT_RGB565;
    s_frame->width = CO5300_WIDTH;
    s_frame->height = CO5300_HEIGHT;
    LOGI("co5300 open ok\n");
    return AVDK_ERR_OK;
}

static void _lcd_close(void)
{
    if (s_lcd) {
        bk_display_close(s_lcd);
        bk_display_delete(s_lcd);
        s_lcd = NULL;
    }
    if (s_frame) {
        frame_buffer_display_free(s_frame);
        s_frame = NULL;
    }
    bk_gpio_set_output_low(LCD_PWR_EN_GPIO);
    LOGI("co5300 closed\n");
}

// ---- bit-banged single-line SPI (bypasses the QSPI controller) ----
// CLK P2, CS P3, SIO0 P4 (MOSI), SIO1 P5 (sampled as MISO), RST P8, TE P9
#define BB_CLK  GPIO_2
#define BB_CS   GPIO_3
#define BB_IO0  GPIO_4
#define BB_IO1  GPIO_5
#define BB_DLY() do { for (volatile int _d = 0; _d < 30; _d++) {} } while (0)

static void _bb_out(gpio_id_t id, int level)
{
    gpio_dev_unmap(id);
    bk_gpio_disable_pull(id);
    bk_gpio_enable_output(id);
    if (level) bk_gpio_set_output_high(id); else bk_gpio_set_output_low(id);
}

static int s_bb_pull_up;   // pull used while reading: a driven line reads the same with both

static void _bb_in(gpio_id_t id)
{
    gpio_dev_unmap(id);
    bk_gpio_disable_output(id);
    bk_gpio_enable_input(id);
    if (s_bb_pull_up) bk_gpio_pull_up(id); else bk_gpio_pull_down(id);
}

static void _bb_byte(uint8_t b)
{
    for (int i = 7; i >= 0; i--) {
        bk_gpio_set_output_low(BB_CLK);
        if (b & (1 << i)) bk_gpio_set_output_high(BB_IO0); else bk_gpio_set_output_low(BB_IO0);
        BB_DLY();
        bk_gpio_set_output_high(BB_CLK);   // sampled on rising edge (mode 0)
        BB_DLY();
    }
    bk_gpio_set_output_low(BB_CLK);
}

static void _bb_write(uint8_t reg, const uint8_t *data, int len)
{
    bk_gpio_set_output_low(BB_CS);
    BB_DLY();
    _bb_byte(0x02); _bb_byte(0x00); _bb_byte(reg); _bb_byte(0x00);
    for (int i = 0; i < len; i++) _bb_byte(data[i]);
    BB_DLY();
    bk_gpio_set_output_high(BB_CS);
    BB_DLY();
}

// returns bytes sampled on SIO1 (r1) and on SIO0 released as input (r0)
static void _bb_read(uint8_t reg, uint8_t *r1, uint8_t *r0, int len)
{
    bk_gpio_set_output_low(BB_CS);
    BB_DLY();
    _bb_byte(0x03); _bb_byte(0x00); _bb_byte(reg); _bb_byte(0x00);
    _bb_in(BB_IO0);
    for (int n = 0; n < len; n++) {
        uint8_t a = 0, b = 0;
        for (int i = 7; i >= 0; i--) {
            bk_gpio_set_output_low(BB_CLK);
            BB_DLY();
            bk_gpio_set_output_high(BB_CLK);
            BB_DLY();
            if (bk_gpio_get_input(BB_IO1)) a |= 1 << i;
            if (bk_gpio_get_input(BB_IO0)) b |= 1 << i;
        }
        r1[n] = a; r0[n] = b;
    }
    bk_gpio_set_output_low(BB_CLK);
    bk_gpio_set_output_high(BB_CS);
    _bb_out(BB_IO0, 0);
    BB_DLY();
}

static int _te_edges(int ms)
{
    gpio_dev_unmap(GPIO_9);
    bk_gpio_enable_input(GPIO_9);
    bk_gpio_pull_down(GPIO_9);
    int edges = 0, last = bk_gpio_get_input(GPIO_9);
    uint64_t t0 = rtos_get_time();
    while (rtos_get_time() - t0 < (uint64_t)ms) {
        int v = bk_gpio_get_input(GPIO_9);
        if (v && !last) edges++;
        last = v;
        for (volatile int d = 0; d < 2000; d++) {}
    }
    return edges;
}

static void cli_lcdbb_cmd(char *pcWriteBuffer, int xWriteBufferLen, int argc, char **argv)
{
    uint8_t r1[3], r0[3], v;

    // panel supply on
    gpio_dev_unmap(LCD_PWR_EN_GPIO);
    bk_gpio_enable_output(LCD_PWR_EN_GPIO);
    bk_gpio_set_output_high(LCD_PWR_EN_GPIO);

    _bb_out(BB_CS, 1);
    _bb_out(BB_CLK, 0);
    _bb_out(BB_IO0, 0);
    _bb_in(BB_IO1);
    _bb_out(GPIO_6, 1);     // SIO2 / SIO3 idle high
    _bb_out(GPIO_7, 1);
    rtos_delay_milliseconds(20);

    _bb_out(LCD_RST_GPIO, 1);
    rtos_delay_milliseconds(10);
    bk_gpio_set_output_low(LCD_RST_GPIO);
    rtos_delay_milliseconds(10);
    bk_gpio_set_output_high(LCD_RST_GPIO);
    rtos_delay_milliseconds(120);

    _bb_read(0x0A, r1, r0, 1);
    LOGI("BB before init: 0x0A sio1=%02x sio0=%02x\n", r1[0], r0[0]);

    v = 0x00; _bb_write(0xFE, &v, 1);
    _bb_write(0x11, NULL, 0);
    rtos_delay_milliseconds(120);
    v = 0x00; _bb_write(0x35, &v, 1);
    v = 0x55; _bb_write(0x3A, &v, 1);
    v = 0x20; _bb_write(0x53, &v, 1);
    _bb_write(0x29, NULL, 0);
    rtos_delay_milliseconds(60);
    v = 0xFF; _bb_write(0x51, &v, 1);

    _bb_read(0x0A, r1, r0, 1);
    LOGI("BB after init: 0x0A sio1=%02x sio0=%02x (expect 9c)\n", r1[0], r0[0]);
    _bb_read(0x04, r1, r0, 3);
    LOGI("BB 0x04 sio1=%02x %02x %02x  sio0=%02x %02x %02x\n", r1[0], r1[1], r1[2], r0[0], r0[1], r0[2]);
    _bb_read(0x0C, r1, r0, 1);
    LOGI("BB 0x0C sio1=%02x sio0=%02x (expect 55)\n", r1[0], r0[0]);
    s_bb_pull_up = 1;
    _bb_in(BB_IO1);
    _bb_read(0x0A, r1, r0, 1);
    LOGI("BB pull-up 0x0A sio1=%02x sio0=%02x (ff = nobody drives the line)\n", r1[0], r0[0]);
    _bb_read(0x04, r1, r0, 3);
    LOGI("BB pull-up 0x04 sio1=%02x %02x %02x  sio0=%02x %02x %02x\n", r1[0], r1[1], r1[2], r0[0], r0[1], r0[2]);
    s_bb_pull_up = 0;
    LOGI("BB TE edges in 500 ms: %d\n", _te_edges(500));

    os_memcpy(pcWriteBuffer, CLI_CMD_RSP_SUCCEED, os_strlen(CLI_CMD_RSP_SUCCEED));
}

// Static levels on the QSPI pins so they can be checked with a multimeter at J3.
//   lcdpin a : P2 SCK=H, P3 CS=L, P4 SIO0=H, P5 SIO1=L, P6 SIO2=H, P7 SIO3=L, P8 RST=H
//   lcdpin b : the opposite levels
static void cli_lcdpin_cmd(char *pcWriteBuffer, int xWriteBufferLen, int argc, char **argv)
{
    int a = !(argc > 1 && argv[1][0] == 'b');
    static const gpio_id_t pins[] = {GPIO_2, GPIO_3, GPIO_4, GPIO_5, GPIO_6, GPIO_7, GPIO_8};
    for (int i = 0; i < 7; i++) {
        int level = ((i % 2) == 0) ? a : !a;
        _bb_out(pins[i], level);
        LOGI("P%d = %d\n", 2 + i, level);
    }
    // Read each pad back: driven high / driven low / floating with pull-up / with pull-down.
    // out1=0 -> pad shorted low; pu=0 -> resistive path to ground.
    for (int i = 0; i < 7; i++) {
        int level = ((i % 2) == 0) ? a : !a;
        bk_gpio_enable_input(pins[i]);
        bk_gpio_set_output_high(pins[i]);
        rtos_delay_milliseconds(2);
        int o1 = bk_gpio_get_input(pins[i]);
        bk_gpio_set_output_low(pins[i]);
        rtos_delay_milliseconds(2);
        int o0 = bk_gpio_get_input(pins[i]);
        bk_gpio_disable_output(pins[i]);
        bk_gpio_pull_up(pins[i]);
        rtos_delay_milliseconds(5);
        int pu = bk_gpio_get_input(pins[i]);
        bk_gpio_pull_down(pins[i]);
        rtos_delay_milliseconds(5);
        int pd = bk_gpio_get_input(pins[i]);
        _bb_out(pins[i], level);
        LOGI("P%d readback: out1=%d out0=%d pu=%d pd=%d\n", 2 + i, o1, o0, pu, pd);
    }
    os_memcpy(pcWriteBuffer, CLI_CMD_RSP_SUCCEED, os_strlen(CLI_CMD_RSP_SUCCEED));
}

// ---- lcdnet: find open J3 joints without probing ----
// Drive a line, release it into the internal pull with one register write, then sample it once after a
// swept delay. Returns how long the old level is held (x100 delay steps): more capacitance = larger.
// Compare with the panel plugged and unplugged.
#define NET_STEPS  96
#define NET_TRIALS 40
static int _net_hold(gpio_id_t id, int level)
{
    volatile uint32_t *reg = (volatile uint32_t *)(SOC_AON_GPIO_REG_BASE + id * 4);
    const uint32_t IN_EN = 1 << 2, OUT_DIS = 1 << 3, PULL_UP = 1 << 4, PULL_EN = 1 << 5;
    uint32_t pull = PULL_EN | (level ? 0 : PULL_UP);
    uint32_t drive = IN_EN | pull | (level ? (1 << 1) : 0);
    uint32_t held = 0;
    gpio_dev_unmap(id);
    for (int step = 0; step < NET_STEPS; step++) {
        for (int t = 0; t < NET_TRIALS; t++) {
            *reg = drive;
            for (volatile int d = 0; d < 60; d++) {}
            uint32_t flag = rtos_disable_int();
            *reg = drive | OUT_DIS;
            for (int k = step; k > 0; k--) __asm volatile("nop\nnop\nnop\nnop");
            uint32_t v = *reg & 1;
            rtos_enable_int(flag);
            held += (v == (uint32_t)level);
        }
    }
    return (int)(held * 100 / NET_TRIALS);
}

static void _i2c_line(gpio_id_t id, int level)   // open drain
{
    if (level) {
        bk_gpio_disable_output(id);
    } else {
        bk_gpio_set_output_low(id);
        bk_gpio_enable_output(id);
    }
    for (volatile int d = 0; d < 600; d++) {}
}

static int _i2c_probe(uint8_t addr)
{
    const gpio_id_t scl = GPIO_0, sda = GPIO_1;
    _i2c_line(sda, 1); _i2c_line(scl, 1);
    _i2c_line(sda, 0); _i2c_line(scl, 0);
    uint8_t b = addr << 1;
    for (int i = 7; i >= 0; i--) {
        _i2c_line(sda, (b >> i) & 1); _i2c_line(scl, 1); _i2c_line(scl, 0);
    }
    _i2c_line(sda, 1); _i2c_line(scl, 1);
    int ack = !bk_gpio_get_input(sda);
    _i2c_line(scl, 0); _i2c_line(sda, 0); _i2c_line(scl, 1); _i2c_line(sda, 1);
    return ack;
}

static void cli_lcdnet_cmd(char *pcWriteBuffer, int xWriteBufferLen, int argc, char **argv)
{
    static const gpio_id_t nets[] = {GPIO_2, GPIO_3, GPIO_4, GPIO_5, GPIO_6, GPIO_7, GPIO_8, GPIO_9, GPIO_14, GPIO_0, GPIO_1};
    static const char *names[] = {"SCK", "CS", "SIO0", "SIO1", "SIO2", "SIO3", "RST", "TE", "TP_RST", "SCL", "SDA"};

    _bb_out(LCD_PWR_EN_GPIO, 1);
    rtos_delay_milliseconds(50);
    for (int i = 0; i < 11; i++) {
        int hi = _net_hold(nets[i], 1), lo = _net_hold(nets[i], 0);
        _bb_in(nets[i]);
        LOGI("NET %s hold_high=%d hold_low=%d\n", names[i], hi, lo);
    }
    _bb_out(BB_CS, 1);
    _bb_out(LCD_RST_GPIO, 1);
    rtos_delay_milliseconds(50);
    _bb_in(GPIO_9);
    bk_gpio_pull_up(GPIO_9);
    rtos_delay_milliseconds(5);
    LOGI("NET TE with pull-up = %d\n", bk_gpio_get_input(GPIO_9));

    _bb_out(GPIO_14, 0);    // TP_RST
    rtos_delay_milliseconds(20);
    bk_gpio_set_output_high(GPIO_14);
    rtos_delay_milliseconds(100);
    _bb_in(GPIO_0); _bb_in(GPIO_1);
    bk_gpio_pull_up(GPIO_0); bk_gpio_pull_up(GPIO_1);
    rtos_delay_milliseconds(2);
    LOGI("NET I2C idle scl=%d sda=%d\n", bk_gpio_get_input(GPIO_0), bk_gpio_get_input(GPIO_1));
    int found = 0;
    for (int a = 0x08; a < 0x78; a++) {
        if (_i2c_probe(a)) { found++; if (found <= 8) LOGI("NET I2C ack 0x%02x\n", a); }
    }
    LOGI("NET I2C total %d (touch = 0x15)\n", found);
    os_memcpy(pcWriteBuffer, CLI_CMD_RSP_SUCCEED, os_strlen(CLI_CMD_RSP_SUCCEED));
}

// Toggle VCI / RST / CS and watch the panel side of the data lines. A control line that changes nothing
// is probably not reaching the panel.
static void cli_lcdctl_cmd(char *pcWriteBuffer, int xWriteBufferLen, int argc, char **argv)
{
    for (int m = 0; m < 8; m++) {
        int vci = !(m & 4), rst = !(m & 2), cs = !(m & 1);
        _bb_out(BB_CLK, 0);
        _bb_out(BB_CS, cs);
        _bb_out(LCD_RST_GPIO, rst);
        _bb_out(LCD_PWR_EN_GPIO, vci);
        rtos_delay_milliseconds(200);
        int r[8];
        for (int i = 0; i < 4; i++) {
            r[i * 2] = _net_hold(GPIO_4 + i, 1);
            r[i * 2 + 1] = _net_hold(GPIO_4 + i, 0);
            _bb_in(GPIO_4 + i);
        }
        int ck1 = _net_hold(BB_CLK, 1), ck0 = _net_hold(BB_CLK, 0);
        int te1 = _net_hold(GPIO_9, 1), te0 = _net_hold(GPIO_9, 0);
        _bb_in(GPIO_9);
        LOGI("CTL vci=%d rst=%d cs=%d SIO0 %d/%d SIO1 %d/%d SIO2 %d/%d SIO3 %d/%d SCK %d/%d TE %d/%d\n",
             vci, rst, cs, r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], ck1, ck0, te1, te0);
    }
    _bb_out(LCD_PWR_EN_GPIO, 1);
    _bb_out(LCD_RST_GPIO, 1);
    _bb_out(BB_CS, 1);
    os_memcpy(pcWriteBuffer, CLI_CMD_RSP_SUCCEED, os_strlen(CLI_CMD_RSP_SUCCEED));
}

#if CONFIG_LCD
// Print the UI frame buffer as runs: "FB y x:len:rgb565 ...", black left out.
// scripts/fb_dump.py turns the log into a PNG.
// The frame buffer on the grid of the face skin, one digit per cell (scripts/face_check.py)
static void _lcd_cells(void)
{
    extern lv_vnd_config_t vendor_config;
    static char line[FACE_S + 1];

    for (int y = 0; y < FACE_S; y++) {
        const uint8_t *row = vendor_config.frame_buffer[0]->frame + (y * 4 + 1) * LCD_WIDTH * 2;
        for (int x = 0; x < FACE_S; x++) {
            uint16_t c = row[x * 8 + 2] << 8 | row[x * 8 + 3];
            line[x] = c == 0 ? '0' : c == 0xF77B ? '1' : c == 0x8C2F ? '2' : c == 0xFB4B ? '3' : '?';
        }
        LOGI("CELL %d %s\n", y, line);
        rtos_delay_milliseconds(12);
    }
}

static void _lcd_dump(void)
{
    extern lv_vnd_config_t vendor_config;
    static char line[160];

    if (!display_module_instance()->isDispReady()) {
        LOGE("display not ready\n");
        return;
    }
    const uint8_t *fb = vendor_config.frame_buffer[0]->frame;
    for (int y = 0; y < LCD_HEIGHT; y++) {
        const uint8_t *row = fb + y * LCD_WIDTH * 2;
        int n = 0;
        for (int x = 0; x < LCD_WIDTH;) {
            uint16_t c = row[x * 2] << 8 | row[x * 2 + 1];
            int e = x + 1;
            while (e < LCD_WIDTH && (row[e * 2] << 8 | row[e * 2 + 1]) == c) e++;
            if (c) {
                n += snprintf(line + n, sizeof(line) - n, " %d:%d:%04x", x, e - x, c);
                if (n > 120) {
                    LOGI("FB %d%s\n", y, line);
                    n = 0;
                    rtos_delay_milliseconds(5);
                }
            }
            x = e;
        }
        if (n) {
            LOGI("FB %d%s\n", y, line);
            rtos_delay_milliseconds(5);
        }
    }
    LOGI("FB end\n");
}
#endif

// Where does the time of a frame go? Sends the same block from PSRAM and from SRAM with different
// DMA burst lengths; 40 MHz quad = 20 bytes/us on the wire.
#define SPEED_LEN   46000               // 50 lines

bk_err_t __real_bk_lcd_qspi_frame_display(qspi_id_t qspi_id, const lcd_device_t *device, uint32_t *data, uint32_t data_len);

static uint32_t _speed_run(dma_id_t id, uint32_t src, uint32_t dst, int sb, int db)
{
    dma_config_t c = {0};
    c.mode = DMA_WORK_MODE_SINGLE;
    c.src.dev = c.dst.dev = DMA_DEV_DTCM;
    c.src.width = c.dst.width = DMA_DATA_WIDTH_32BITS;
    c.src.addr_inc_en = c.dst.addr_inc_en = DMA_ADDR_INC_ENABLE;
    c.src.start_addr = src;
    c.src.end_addr = src + SPEED_LEN;
    c.dst.start_addr = dst;
    c.dst.end_addr = dst + SPEED_LEN;
    bk_dma_init(id, &c);
    bk_dma_set_transfer_len(id, SPEED_LEN);
    bk_dma_set_src_sec_attr(id, DMA_ATTR_SEC);      // without these the writes are dropped silently
    bk_dma_set_dest_sec_attr(id, DMA_ATTR_SEC);
    bk_dma_set_src_burst_len(id, sb);
    bk_dma_set_dest_burst_len(id, db);
    uint64_t t = bk_aon_rtc_get_us();
    bk_dma_start(id);
    while (bk_dma_get_enable_status(id) && bk_aon_rtc_get_us() - t < 50000) {}
    uint32_t us = (uint32_t)(bk_aon_rtc_get_us() - t);
    bk_dma_stop(id);
    return us;
}

static void _lcd_speed(void)
{
    // CMD_A_CFG1: 2 bits per command byte (0 = 1 line, 2 = 4 lines, 3 = end of command)
    volatile uint32_t *cmd_a_cfg1 = (volatile uint32_t *)SOC_QSPI1_REG_BASE + 0xA;
    const uint32_t old = *cmd_a_cfg1;
    const uint32_t cfgs[] = {old, 0x300, 0x3AA, 0xE, 0x3};
    uint8_t *sram = os_malloc(SPEED_LEN), *sram2 = os_malloc(SPEED_LEN);
    dma_id_t id = bk_dma_alloc(DMA_DEV_DTCM);
    lcd_qspi_write_config_t w = lcd_device_co5300.qspi->pixel_write_config;

    if (!sram || !sram2 || id >= DMA_ID_MAX) {
        LOGE("SPEED no memory or DMA channel\n");
        goto out;
    }
    os_memset(sram, 0x18, SPEED_LEN);
    for (int i = 0; i < 3; i++) {
        uint64_t t = bk_aon_rtc_get_us();
        __real_bk_lcd_qspi_frame_display(LCD_QSPI_ID, &lcd_device_co5300, (uint32_t *)s_frame->frame, s_frame->size);
        bk_lcd_qspi_wait_display_complete(LCD_QSPI_ID, &lcd_device_co5300);
        LOGI("SPEED SDK whole frame %d us\n", (int)(bk_aon_rtc_get_us() - t));
    }
    LOGI("SPEED CMD_A l %08x h %08x cfg1 %08x cfg2 %08x\n", cmd_a_cfg1[-2], cmd_a_cfg1[-1], old, cmd_a_cfg1[1]);
    for (int k = 0; k < (int)(sizeof(cfgs) / sizeof(cfgs[0])); k++) {
        *cmd_a_cfg1 = cfgs[k];
        bk_lcd_qspi_quad_write_start(LCD_QSPI_ID, w, 0);
        uint32_t a = _speed_run(id, (uint32_t)s_frame->frame, LCD_QSPI1_DATA_ADDR, 3, 3);
        bk_delay_us(50);
        bk_lcd_qspi_quad_write_stop(LCD_QSPI_ID);
        bk_lcd_qspi_quad_write_start(LCD_QSPI_ID, w, 0);
        uint32_t b = _speed_run(id, (uint32_t)sram, LCD_QSPI1_DATA_ADDR, 3, 3);
        bk_delay_us(50);
        bk_lcd_qspi_quad_write_stop(LCD_QSPI_ID);
        uint64_t t = bk_aon_rtc_get_us();
        __real_bk_lcd_qspi_frame_display(LCD_QSPI_ID, &lcd_device_co5300, (uint32_t *)s_frame->frame, s_frame->size);
        bk_lcd_qspi_wait_display_complete(LCD_QSPI_ID, &lcd_device_co5300);
        LOGI("SPEED cfg1 %03x: psram-lcd %d, sram-lcd %d, whole frame %d us\n", cfgs[k], a, b, (int)(bk_aon_rtc_get_us() - t));
    }
    *cmd_a_cfg1 = old;
out:
    if (id < DMA_ID_MAX) {
        bk_dma_free(DMA_DEV_DTCM, id);
    }
    os_free(sram);
    os_free(sram2);
}

static void cli_lcd_cmd(char *pcWriteBuffer, int xWriteBufferLen, int argc, char **argv)
{
    avdk_err_t ret = AVDK_ERR_OK;
    const char *op = argc > 1 ? argv[1] : "open";

    if (os_strcmp(op, "close") == 0) {
        _lcd_close();
        goto out;
    }

#if CONFIG_LCD
    if (os_strcmp(op, "touch") == 0 && argc > 3) {
        touch_cst820_fake(os_strtoul(argv[2], NULL, 10), os_strtoul(argv[3], NULL, 10),
                          argc > 4 ? os_strtoul(argv[4], NULL, 10) : 0, argc > 5 ? os_strtoul(argv[5], NULL, 10) : 80);
        goto out;
    }
    if (os_strcmp(op, "shake") == 0) {
        imu_fake_until = rtos_get_time() + 1500;
        goto out;
    }
    if (os_strcmp(op, "hour") == 0 && argc > 2) {        // pretend it is that hour, until the next start
        lv_vendor_disp_lock();
        app_ui_face_set_clock(os_strtoul(argv[2], NULL, 10) * 3600);
        lv_vendor_disp_unlock();
        goto out;
    }
    if (os_strcmp(op, "talk") == 0) {       // an answer of three sentences, as from the server
        static const char *const t[] = {"嗨，", "我在呢！", "有什么我可以帮你的吗？"};
        static const uint16_t ms[] = {660, 1080, 1800};
        volatile system_status_e *st = (volatile system_status_e *)&system_manager_instance()->m_system_status;
        system_status_e was = *st;
        *st = SYSTEM_STATUS_PLAYING;
        for (int i = 0; i < 3; i++) {
            app_ui_display_chat_message((char *)t[i]);
            rtos_delay_milliseconds(ms[i]);
        }
        rtos_delay_milliseconds(argc > 2 ? 3000 : 0);
        *st = was;
        goto out;
    }
    if (os_strcmp(op, "sense") == 0) {
        battery_t b = battery_get();
        LOGI("BAT %d %%, %d mV, usb %d, charging %d\n", b.percent, b.mv, b.usb, b.charging);
        imu_log = true;
        goto out;
    }
    if (os_strcmp(op, "cells") == 0) {
        _lcd_cells();
        goto out;
    }
    if (os_strcmp(op, "dump") == 0) {
        _lcd_dump();
        goto out;
    }
    if (os_strcmp(op, "face") == 0 || os_strcmp(op, "emo") == 0 || os_strcmp(op, "skin") == 0 ||
        os_strcmp(op, "say") == 0) {
        char *name = argc > 2 ? argv[2] : "auto";
        if (!display_module_instance()->isDispReady()) {
            LOGE("display not ready\n");
            goto out;
        }
        if (os_strcmp(op, "say") == 0) {
            app_ui_display_chat_message(name);
            goto out;
        }
        if (os_strcmp(op, "emo") == 0) {
            app_ui_display_chat_emotion(name);
            goto out;
        }
        lv_vendor_disp_lock();
        if (os_strcmp(op, "skin") == 0) {
            app_ui_set_skin(os_strcmp(name, "text") == 0 ? APP_UI_SKIN_TEXT :
                            os_strcmp(name, "mac") == 0 ? APP_UI_SKIN_MAC : APP_UI_SKIN_FACE);
        } else {
            app_ui_face_test(os_strcmp(name, "auto") == 0 ? FACE_AUTO : mac_by_name(name),
                             argc > 3 ? os_strtoul(argv[3], NULL, 10) : -1);
        }
        lv_vendor_disp_unlock();
        goto out;
    }
#endif

    ret = _lcd_open();
    if (ret != AVDK_ERR_OK) {
        goto out;
    }

    if (os_strcmp(op, "speed") == 0) {
        _lcd_speed();
        goto out;
    } else if (os_strcmp(op, "te") == 0) {
        // CO5300 drives TE (P9) at the frame rate once sleep-out + 0x35 were accepted
        gpio_dev_unmap(GPIO_9);
        bk_gpio_enable_input(GPIO_9);
        bk_gpio_pull_down(GPIO_9);
        int edges = 0, last = bk_gpio_get_input(GPIO_9), highs = 0, total = 0;
        uint64_t t0 = rtos_get_time();
        while (rtos_get_time() - t0 < 500) {
            int v = bk_gpio_get_input(GPIO_9);
            if (v && !last) edges++;
            highs += v;
            total++;
            last = v;
            for (volatile int d = 0; d < 2000; d++) {}
        }
        LOGI("TE rising edges in 500 ms: %d, high %d of %d samples\n", edges, highs, total);
        lcd_co5300_sync_start();
        goto out;
    } else if (os_strcmp(op, "i2c") == 0) {
        // touch CST820 (0x15) sits on the same FPC; IMU (0x6A) is on the board as a reference
        gpio_dev_unmap(GPIO_14);                    // TP_RST
        bk_gpio_enable_output(GPIO_14);
        bk_gpio_set_output_low(GPIO_14);
        rtos_delay_milliseconds(10);
        bk_gpio_set_output_high(GPIO_14);
        rtos_delay_milliseconds(60);
        i2c_config_t ic = {0};
        ic.baud_rate = 100000;
        ic.addr_mode = I2C_ADDR_MODE_7BIT;
        bk_i2c_driver_init();
        bk_i2c_init(I2C_ID_1, &ic);
        for (uint32_t a = 0x08; a < 0x78; a++) {
            uint8_t b = 0;
            if (bk_i2c_master_read(I2C_ID_1, a, &b, 1, 20) == BK_OK) {
                LOGI("i2c ack at 0x%02x\n", a);
            }
        }
        LOGI("i2c scan done\n");
        goto out;
    } else if (os_strcmp(op, "id") == 0) {
        // 0x04 ID, 0x0A power mode (0x9C = sleep out + display on), 0x0C pixel format, 0xDA..0xDC ID1..3
        static const uint8_t regs[][2] = {{0x04, 3}, {0x0A, 1}, {0x0C, 1}, {0xDA, 1}, {0xDB, 1}, {0xDC, 1}};
        for (int i = 0; i < (int)(sizeof(regs) / sizeof(regs[0])); i++) {
            uint8_t v[4] = {0};
            bk_err_t r = bk_lcd_qspi_read_data(LCD_QSPI_ID, v, &lcd_device_co5300, regs[i][0], regs[i][1]);
            LOGI("reg 0x%02x (ret %d): %02x %02x %02x\n", regs[i][0], r, v[0], v[1], v[2]);
        }
        goto out;
    } else if (os_strcmp(op, "bl") == 0) {
        uint8_t level = argc > 2 ? (uint8_t)os_strtoul(argv[2], NULL, 0) : 0xFF;
        bk_lcd_qspi_send_cmd(LCD_QSPI_ID, 0x02, 0x51, &level, 1);
        LOGI("brightness 0x%02x\n", level);
        goto out;
    } else if (os_strcmp(op, "open") == 0 || os_strcmp(op, "red") == 0) {
        _fill(0xF800);
    } else if (os_strcmp(op, "green") == 0) {
        _fill(0x07E0);
    } else if (os_strcmp(op, "blue") == 0) {
        _fill(0x001F);
    } else if (os_strcmp(op, "white") == 0) {
        _fill(0xFFFF);
    } else if (os_strcmp(op, "black") == 0) {
        _fill(0x0000);
    } else if (os_strcmp(op, "bars") == 0) {
        _fill_bars();
    } else {
        LOGE("usage: lcd open|red|green|blue|white|black|bars|close\n");
        ret = AVDK_ERR_GENERIC;
        goto out;
    }

    ret = bk_display_flush(s_lcd, s_frame, _frame_free_cb);
    LOGI("flush %s ret=%d\n", op, ret);

out:
    {
        const char *msg = (ret == AVDK_ERR_OK) ? CLI_CMD_RSP_SUCCEED : CLI_CMD_RSP_ERROR;
        os_memcpy(pcWriteBuffer, msg, os_strlen(msg));
    }
}

// lcdgram regs : pin and QSPI1 registers while the UI runs
// lcdgram      : read pixels back from the panel RAM by bit-banging (reboot afterwards)
static void cli_lcdgram_cmd(char *pcWriteBuffer, int xWriteBufferLen, int argc, char **argv)
{
    if (argc > 1) {
        for (int i = 2; i <= 9; i++) {
            LOGI("REG P%d = %08x\n", i, *(volatile uint32_t *)(SOC_AON_GPIO_REG_BASE + i * 4));
        }
        LOGI("REG P16 = %08x\n", *(volatile uint32_t *)(SOC_AON_GPIO_REG_BASE + 16 * 4));
        for (int i = 0; i < 0x20; i += 4) {
            volatile uint32_t *q = (volatile uint32_t *)(SOC_QSPI1_REG_BASE + i * 4);
            LOGI("REG QSPI+%02x: %08x %08x %08x %08x\n", i, q[0], q[1], q[2], q[3]);
        }
    } else {
        static const uint16_t rows[] = {0, 1, 20, 52, 160, 230, 300, 459};
        uint8_t r1[24], r0[24];
        _bb_out(BB_CS, 1);
        _bb_out(BB_CLK, 0);
        _bb_out(BB_IO0, 0);
        _bb_in(BB_IO1);
        _bb_out(GPIO_6, 1);
        _bb_out(GPIO_7, 1);
        _bb_read(0x0A, r1, r0, 1);
        LOGI("GRAM 0x0A=%02x\n", r0[0]);
        _bb_read(0x0C, r1, r0, 1);
        LOGI("GRAM 0x0C=%02x\n", r0[0]);
        static const uint8_t regs[] = {0x05, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x45, 0x52, 0x54, 0x56, 0x59, 0x64, 0xAA, 0xC4};
        for (int k = 0; k < (int)sizeof(regs); k++) {
            _bb_read(regs[k], r1, r0, 4);
            LOGI("PREG %02x: %02x %02x %02x %02x\n", regs[k], r0[0], r0[1], r0[2], r0[3]);
        }
        for (int k = 0; k < 8; k++) {
            uint16_t x = 10 + 160, y = rows[k];
            uint8_t c[4] = {x >> 8, x & 0xff, (x + 7) >> 8, (x + 7) & 0xff};
            uint8_t r[4] = {y >> 8, y & 0xff, y >> 8, y & 0xff};
            _bb_write(0x2A, c, 4);
            _bb_write(0x2B, r, 4);
            _bb_read(0x2E, r1, r0, 24);
            LOGI("GRAM y=%d: %02x%02x%02x %02x%02x%02x %02x%02x%02x %02x%02x%02x %02x%02x%02x %02x%02x%02x\n", y,
                 r0[0], r0[1], r0[2], r0[3], r0[4], r0[5], r0[6], r0[7], r0[8],
                 r0[9], r0[10], r0[11], r0[12], r0[13], r0[14], r0[15], r0[16], r0[17]);
        }
    }
    if (argc <= 1) {
        // reference: write known pixels with the bit-banged bus and read them back
        static const uint16_t px[] = {0x0000, 0xFFFF, 0xF800, 0x07E0, 0x001F};
        uint8_t r0[24], r1[24], w[16];
        const uint8_t row[4] = {459 >> 8, 459 & 0xff, 459 >> 8, 459 & 0xff};
        _bb_write(0x2B, row, 4);
        for (int k = 0; k < 5; k++) {
            for (int i = 0; i < 16; i += 2) { w[i] = px[k] >> 8; w[i + 1] = px[k] & 0xff; }
            _bb_write(0x2C, w, 16);
            _bb_read(0x2E, r1, r0, 9);
            LOGI("GRAM wrote %04x read %02x%02x%02x %02x%02x%02x %02x%02x%02x\n", px[k],
                 r0[0], r0[1], r0[2], r0[3], r0[4], r0[5], r0[6], r0[7], r0[8]);
        }
    }
    os_memcpy(pcWriteBuffer, CLI_CMD_RSP_SUCCEED, os_strlen(CLI_CMD_RSP_SUCCEED));
}

#if CONFIG_PROTOCOL_IOT_MCP
// Calls a tool as the server would; the answer goes to the log. "mcp list" asks for the tool list.
static void cli_mcp_cmd(char *pcWriteBuffer, int xWriteBufferLen, int argc, char **argv)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *params = cJSON_AddObjectToObject(root, "params");
    const char *tool = argc > 1 ? argv[1] : "list";
    bool list = os_strcmp(tool, "list") == 0;

    cJSON_AddStringToObject(root, "jsonrpc", "2.0");
    cJSON_AddNumberToObject(root, "id", -1);
    cJSON_AddStringToObject(root, "method", list ? "tools/list" : "tools/call");
    if (!list) {
        cJSON_AddStringToObject(params, "name", tool);
        cJSON *args = cJSON_AddObjectToObject(params, "arguments");
        for (int i = 2; i < argc; i++) {
            char *v = strchr(argv[i], '=');
            if (!v) {
                continue;
            }
            *v++ = 0;
            if ((*v >= '0' && *v <= '9') || *v == '-') {
                cJSON_AddNumberToObject(args, argv[i], atoi(v));
            } else {
                cJSON_AddStringToObject(args, argv[i], v);
            }
        }
    }
    mcp_server_instance()->recv_msg_cb(root);
    cJSON_Delete(root);
    os_memcpy(pcWriteBuffer, CLI_CMD_RSP_SUCCEED, os_strlen(CLI_CMD_RSP_SUCCEED));
}
#endif

static const struct cli_command s_lcd_cmds[] = {
#if CONFIG_PROTOCOL_IOT_MCP
    {"mcp", "mcp list | mcp <tool> [name=value ...]: try a voice tool", cli_mcp_cmd},
#endif
    {"lcdgram", "lcdgram [regs]: panel RAM read-back / registers", cli_lcdgram_cmd},
    {"lcd", "lcd open|red|green|blue|white|black|bars|close", cli_lcd_cmd},
    {"lcdbb", "bit-banged SPI test of the CO5300 (no QSPI controller)", cli_lcdbb_cmd},
    {"lcdnet", "find open J3 joints (line capacitance, TE, touch I2C)", cli_lcdnet_cmd},
    {"lcdctl", "toggle VCI/RST/CS and watch the panel data lines", cli_lcdctl_cmd},
    {"lcdpin", "lcdpin a|b: static levels on P2..P8 for probing J3", cli_lcdpin_cmd},
};

int cli_app_lcd_init(void)
{
    return cli_register_commands(s_lcd_cmds, sizeof(s_lcd_cmds) / sizeof(struct cli_command));
}
