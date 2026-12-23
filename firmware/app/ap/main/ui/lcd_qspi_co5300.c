// CO5300 AMOLED panel driver for the BK display framework (QSPI, RGB565).
// Panel: OSPTEK AM200Q460460FLS1, 2.0" 460x460, CO5300 controller.
// Init sequence and timing come from the vendor examples:
//   https://gitee.com/osptek/display-amoled-2inch-460x460 (esp32s3-idf5-co5300-qspi-*)
// The controller RAM is 480 columns wide; the glass starts at column 10, so the column window
// is 10..469. The BK QSPI driver sets a 0-based window before running init_cmd, and refresh-by-frame
// never sets it again, so the 0x2A/0x2B commands below decide the final window.

#include <common/bk_include.h>
#include <driver/lcd_types.h>
#include <os/os.h>
#include "FreeRTOS.h"
#include "task.h"
#include <driver/lcd_qspi.h>
#include <driver/gpio.h>
#include <driver/aon_rtc.h>
#include <soc/soc.h>
#include "gpio_driver.h"
#include "lcd_qspi_co5300.h"

#define CO5300_REG_WRITE_CMD    0x02
#define CO5300_REG_READ_CMD     0x03

#define CO5300_X_GAP            10
#define CO5300_X_START          (CO5300_X_GAP)
#define CO5300_X_END            (CO5300_X_GAP + CO5300_WIDTH - 1)
#define CO5300_Y_START          0
#define CO5300_Y_END            (CO5300_HEIGHT - 1)

#define HI(v)   (((v) >> 8) & 0xFF)
#define LO(v)   ((v) & 0xFF)

// {cmd, data, len}; len 0xFF = delay data[0] ms
static const lcd_qspi_init_cmd_t co5300_init_cmds[] =
{
    {0xFE, {0x00}, 1},                  // command page 0
    {0x11, {0x00}, 0},                  // sleep out
    {0x00, {120}, 0xFF},
    {0x35, {0x00}, 1},                  // TE on (V-blank)
    {0xFE, {0x00}, 1},
    {0xC4, {0x80}, 1},                  // SPI mode control (vendor value)
    {0x3A, {0x55}, 1},                  // RGB565
    {0x53, {0x20}, 1},                  // brightness control on
    {0x63, {0xFF}, 1},                  // HBM brightness
    {0x2A, {HI(CO5300_X_START), LO(CO5300_X_START), HI(CO5300_X_END), LO(CO5300_X_END)}, 4},
    {0x2B, {HI(CO5300_Y_START), LO(CO5300_Y_START), HI(CO5300_Y_END), LO(CO5300_Y_END)}, 4},
    {0x29, {0x00}, 0},                  // display on
    {0x00, {60}, 0xFF},
    {0x51, {0xCC}, 1},                  // brightness ~80 %
    {0x58, {0x07}, 1},                  // vendor value
    {0x00, {10}, 0xFF},
};

// Pixel write: 0x32 (quad data) | 0x00 | 0x2C (RAM write) | 0x00
static uint8_t co5300_pixel_cmd[4] = {0x32, 0x00, 0x2C, 0x00};

static const lcd_qspi_t lcd_qspi_co5300_config =
{
    .clk = LCD_QSPI_40M,
    .refresh_method = LCD_QSPI_REFRESH_BY_FRAME,
    .reg_write_cmd = CO5300_REG_WRITE_CMD,
    .reg_read_cmd = CO5300_REG_READ_CMD,
    .reg_read_config.dummy_clk = 0,
    .reg_read_config.dummy_mode = LCD_QSPI_NO_INSERT_DUMMMY_CLK,
    .pixel_write_config.cmd = co5300_pixel_cmd,
    .pixel_write_config.cmd_len = sizeof(co5300_pixel_cmd),
    .init_cmd = co5300_init_cmds,
    .device_init_cmd_len = sizeof(co5300_init_cmds) / sizeof(lcd_qspi_init_cmd_t),
    .refresh_config = {0},
    .frame_len = CO5300_WIDTH * CO5300_HEIGHT * 2,
};

// The id is only used by get_lcd_device_by_id(); this device is passed by pointer.
const lcd_device_t lcd_device_co5300 =
{
    .id = LCD_DEVICE_UNKNOW,
    .name = "co5300",
    .type = LCD_TYPE_QSPI,
    .width = CO5300_WIDTH,
    .height = CO5300_HEIGHT,
    .qspi = &lcd_qspi_co5300_config,
    .init = NULL,
    .off = NULL,
};

// The DMA writes pixels through the memory window of the QSPI controller. For every 64-byte burst the
// controller runs a command phase first; the SDK masks its clock (disable_cmd_sck), so the panel never
// sees it, but it still takes time. The SDK leaves CMD_A_CFG1 at 0 = 8 bytes on one line = 64 clocks,
// against 128 clocks of pixel data. 0xE = one byte on four lines, then end of command: 2 clocks.
// Measured with `ap_cmd lcd speed` at 40 MHz: 34.8 -> 23.9 ms per frame.
#define QSPI_CMD_A_CFG1     (*((volatile uint32_t *)SOC_QSPI1_REG_BASE + 0xA))

void lcd_co5300_fast_write(void)
{
    QSPI_CMD_A_CFG1 = 0xE;
}

// --- tearing-free start -------------------------------------------------------------------------
// TE is high for 0.43 ms during V-blank, 60 times a second; the scan of the panel RAM starts when it
// falls and takes 16.2 ms. Writing a frame takes 24.2 ms at most. So the scan is always the faster one:
//   - it must be ahead of the write from the start: begin after TE has fallen;
//   - the next scan (16.7 ms later) must not catch up before the last line:
//     start + 24.2 < 16.7 + 16.2, so begin at most 8.7 ms after TE has fallen.
// Otherwise wait for the next TE. With the 2 ms limit below a frame always takes two scans, an even
// 30 frames/s. A limit of 8.3 ms would give 40, but frames would last one and two scans in turn.
#define TE_GPIO             GPIO_9
#define TE_LATEST_US        2000
#define DISP_TASK_PRIO      8           // FreeRTOS priority, higher number = more urgent
#define TE_TIMEOUT_MS       40          // panel asleep or TE missing: send anyway

static beken_semaphore_t s_te_sem;
static volatile uint32_t s_te_us;
static lcd_co5300_sync_stat_t s_stat;

static void _te_isr(gpio_id_t gpio_id)
{
    s_te_us = (uint32_t)bk_aon_rtc_get_us();
    rtos_set_semaphore(&s_te_sem);
}

void lcd_co5300_sync_start(void)
{
    if (!s_te_sem && rtos_init_semaphore_ex(&s_te_sem, 1, 0) != BK_OK) {
        s_te_sem = NULL;
        return;
    }
    gpio_dev_unmap(TE_GPIO);
    bk_gpio_disable_output(TE_GPIO);
    bk_gpio_enable_input(TE_GPIO);
    bk_gpio_pull_down(TE_GPIO);
    bk_gpio_register_isr(TE_GPIO, _te_isr);
    bk_gpio_set_interrupt_type(TE_GPIO, GPIO_INT_TYPE_FALLING_EDGE);
    bk_gpio_clear_interrupt(TE_GPIO);
    bk_gpio_enable_interrupt(TE_GPIO);
}

void lcd_co5300_sync_stat(lcd_co5300_sync_stat_t *stat)
{
    *stat = s_stat;
    os_memset(&s_stat, 0, sizeof(s_stat));
}

static volatile int s_level = -1;       // for register 0x51, -1 = nothing to do

void lcd_co5300_brightness(int percent)
{
    percent = percent < 0 ? 0 : percent > 100 ? 100 : percent;
    s_level = (percent * 255 + 50) / 100;
}

static void _te_wait(void)
{
    bool waited = false;

    while (1) {
        rtos_get_semaphore(&s_te_sem, BEKEN_NO_WAIT);       // drop an old TE, then look at the clock
        uint32_t phase = (uint32_t)bk_aon_rtc_get_us() - s_te_us;
        if (phase <= TE_LATEST_US) {
            s_stat.max_phase = phase > s_stat.max_phase ? phase : s_stat.max_phase;
            break;
        }
        waited = true;
        if (rtos_get_semaphore(&s_te_sem, TE_TIMEOUT_MS) != BK_OK) {
            s_stat.timeouts++;
            break;
        }
    }
    s_stat.frames++;
    s_stat.waited += waited;
}

// The linker sends every call of bk_lcd_qspi_frame_display() here (--wrap in CMakeLists.txt). The SDK
// calls it from its display task as soon as the previous frame has left the wire.
bk_err_t __real_bk_lcd_qspi_frame_display(qspi_id_t qspi_id, const lcd_device_t *device, uint32_t *data, uint32_t data_len);

bk_err_t __wrap_bk_lcd_qspi_frame_display(qspi_id_t qspi_id, const lcd_device_t *device, uint32_t *data, uint32_t data_len)
{
    static bool prio_set;

    // This is the SDK's display task. It only works for some microseconds per frame, but at its default
    // priority (3) drawing kept it up to 12 ms from seeing TE.
    if (!prio_set) {
        prio_set = true;
        vTaskPrioritySet(NULL, DISP_TASK_PRIO);
    }
    if (s_level >= 0) {                 // nothing is on the wire now
        uint8_t level = (uint8_t)s_level;
        s_level = -1;
        bk_lcd_qspi_send_cmd(qspi_id, CO5300_REG_WRITE_CMD, 0x51, &level, 1);
    }
    if (s_te_sem) {
        _te_wait();
    }
    return __real_bk_lcd_qspi_frame_display(qspi_id, device, data, data_len);
}
