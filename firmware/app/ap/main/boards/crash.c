// After a crash the SDK prints all memory to the serial port before it restarts, 6.5 minutes in which
// the device looks dead. Keep what is short and says the most: registers and the call stacks of all
// tasks. CONFIG_MEMDUMP_ALL=n leaves out the internal memory; the two parts below have no switch, so
// they are replaced at link time (see ap/CMakeLists.txt).
//
// To get the full dump for a hard case: CONFIG_MEMDUMP_ALL=y in ap/config/bk7258_ap/config, it brings
// back the parts below too.
#include <stdint.h>
#include <common/bk_include.h>

extern uint32_t arch_is_enter_exception(void);
void __real_bk_psram_heap_dump_data(void);
void __real_os_dump_memory_stats(uint32_t start_tick, uint32_t ticks_since_malloc, const char *task);

void __wrap_bk_psram_heap_dump_data(void)
{
#if CONFIG_MEMDUMP_ALL
    __real_bk_psram_heap_dump_data();
#endif
}

void __wrap_os_dump_memory_stats(uint32_t start_tick, uint32_t ticks_since_malloc, const char *task)
{
#if !CONFIG_MEMDUMP_ALL
    if (arch_is_enter_exception()) {
        return;
    }
#endif
    __real_os_dump_memory_stats(start_tick, ticks_since_malloc, task);      // the serial command
}
