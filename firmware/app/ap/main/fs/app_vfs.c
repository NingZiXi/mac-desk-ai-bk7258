#include <os/os.h>
#include <components/log.h>
#include "bk_posix.h"
#include "driver/flash_partition.h"

#include "app_vfs.h"

#define TAG "vfs"

#define LOGE(format, ...) BK_LOGE(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGI(format, ...) BK_LOGI(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGD(format, ...) BK_LOGD(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)
#define LOGW(format, ...) BK_LOGW(TAG, "[%s][%d] " format, __func__, __LINE__, ##__VA_ARGS__)

#if CONFIG_FATFS
static bk_err_t _mount_fatfs(void)
{
    static bool is_mounted = false;
    struct bk_fatfs_partition partition;
    char *fs_name = NULL;
    bk_err_t ret = BK_OK;

    LOGI("mount fatfs\r\n");

    if (is_mounted) {
        LOGI("fatfs already mounted\r\n");
        return BK_OK;
    }

    fs_name = "fatfs";
    partition.part_type = FATFS_DEVICE;
#if CONFIG_FATFS_SDCARD
    partition.part_dev.device_name = FATFS_DEV_SDCARD;
    partition.mount_path = VFS_SD_0_PATITION_0;
#else
    partition.part_dev.device_name = FATFS_DEV_FLASH;
    partition.mount_path = VFS_INTERNAL_FLASH_PATITION_0;
#endif

    ret = mount("SOURCE_NONE", partition.mount_path, fs_name, 0, &partition);
    if (ret != BK_OK) {
        LOGE("mount fatfs fail, ret: %d\r\n", ret);
        return BK_FAIL;
    }

    is_mounted = true;

    return BK_OK;
}
#endif

#if CONFIG_LITTLEFS
static bk_err_t _mount_littlefs(void)
{
    static bool is_mounted = false;
    struct bk_little_fs_partition partition;
    char *fs_name = NULL;
    bk_logic_partition_t *pt = NULL;
    bk_err_t ret = BK_OK;

    LOGI("mount littlefs\r\n");

    if (is_mounted) {
        LOGI("littlefs already mounted\r\n");
        return BK_OK;
    }

    pt = bk_flash_partition_get_info(BK_PARTITION_USR_CONFIG);
    if (pt == NULL) {
        LOGE("get usr_config partition fail\r\n");
        return BK_FAIL;
    }

    fs_name = "littlefs";
    partition.part_type = LFS_FLASH;
    partition.part_flash.start_addr = pt->partition_start_addr;
    partition.part_flash.size = pt->partition_length;
    partition.mount_path = VFS_INTERNAL_FLASH_PATITION_0;

    ret = mount("SOURCE_NONE", partition.mount_path, fs_name, 0, &partition);
    if (ret != BK_OK) {
        LOGE("mount littlefs fail, ret: %d\r\n", ret);
        return BK_FAIL;
    }

    is_mounted = true;

    return BK_OK;
}
#endif

bk_err_t app_vfs_init(void)
{
#if CONFIG_FATFS
    _mount_fatfs();
#endif

#if CONFIG_LITTLEFS
    _mount_littlefs();
#endif

    return BK_OK;
}