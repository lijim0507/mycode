/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/

#define TAG "WEB_OTA_SLOT"

#include "web_ota_slot.h"

#include <stdbool.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_log.h"
#include "esp_ota_ops.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

/**
 * @brief 把镜像头里的定长字段拷成 NUL 结尾字符串
 *
 * esp_app_desc_t 的 version / project_name 是 32 字节定长数组，可能没有
 * 结尾 NUL，所以按 dst_size - 1 截断后强制补 0。
 *
 * @param dst  目标缓冲
 * @param src  源字段
 * @param size 目标缓冲字节数
 */
static void web_ota_slot_copy_text(char *dst, const char *src, uint32_t size);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/** @brief 本次写入的 OTA 句柄。 */
static esp_ota_handle_t g_handle;

/** @brief 本次写入的目标分区；NULL = 没有会话。 */
static const esp_partition_t *g_target;

/** @brief 是否已有打开的写入会话。 */
static bool g_open;

/** @brief 当前运行固件的版本串。 */
static char g_running_version[WEB_OTA_TEXT_MAX];

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

void web_ota_slot_confirm_boot(void)
{
    const esp_app_desc_t *desc = esp_app_get_description();
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_err_t ret;

    if (desc != NULL)
    {
        web_ota_slot_copy_text(g_running_version, desc->version, sizeof(g_running_version));
    }

    ret = esp_ota_mark_app_valid_cancel_rollback();
    if (ret == ESP_OK)
    {
        ESP_LOGI(TAG, "running app confirmed: partition=%s version=%s", (running != NULL) ? running->label : "?",
                 g_running_version);
    }
    else
    {
        /* 未开启回滚保护时该调用没有意义，按警告记录即可，不阻断启动 */
        ESP_LOGW(TAG, "confirm running app failed: %s", esp_err_to_name(ret));
    }
}

const char *web_ota_slot_running_version(void)
{
    return g_running_version;
}

int web_ota_slot_open(uint32_t total)
{
    esp_err_t ret;

    if (g_open)
    {
        ESP_LOGE(TAG, "another upload is in progress");
        return -1;
    }

    g_target = esp_ota_get_next_update_partition(NULL);
    if (g_target == NULL)
    {
        ESP_LOGE(TAG, "no OTA update partition (partition table needs two OTA slots)");
        return -1;
    }

    ret = esp_ota_begin(g_target, total, &g_handle);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "esp_ota_begin(%s, %u) failed: %s", g_target->label, (unsigned)total, esp_err_to_name(ret));
        g_target = NULL;
        return -1;
    }

    g_open = true;
    ESP_LOGI(TAG, "receiving into %s (%u bytes)", g_target->label, (unsigned)total);
    return 0;
}

int web_ota_slot_write(const void *p_data, uint32_t len)
{
    esp_err_t ret;

    if (!g_open)
    {
        return -1;
    }

    ret = esp_ota_write(g_handle, p_data, len);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "esp_ota_write failed: %s", esp_err_to_name(ret));
        return -1;
    }

    return 0;
}

int web_ota_slot_finish(const char *p_expected_project, web_ota_slot_info_t *p_out)
{
    esp_app_desc_t desc;
    esp_err_t ret;

    if (!g_open)
    {
        return -1;
    }

    /* 校验并释放句柄：此后无论成功失败都不能再写 */
    ret = esp_ota_end(g_handle);
    g_open = false;
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "image verify failed: %s", esp_err_to_name(ret));
        return -1;
    }

    ret = esp_ota_get_partition_description(g_target, &desc);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "read image description failed: %s", esp_err_to_name(ret));
        return -1;
    }

    /* 工程名校验：挡住"把别的工程镜像写进本机启动槽" */
    if ((p_expected_project != NULL) && (p_expected_project[0] != '\0') &&
        (strncmp(desc.project_name, p_expected_project, WEB_OTA_TEXT_MAX) != 0))
    {
        ESP_LOGE(TAG, "project mismatch: image=\"%s\" expected=\"%s\"", desc.project_name, p_expected_project);
        return -2;
    }

    if (p_out != NULL)
    {
        web_ota_slot_copy_text(p_out->version, desc.version, sizeof(p_out->version));
        web_ota_slot_copy_text(p_out->project, desc.project_name, sizeof(p_out->project));
        web_ota_slot_copy_text(p_out->partition, g_target->label, sizeof(p_out->partition));
    }

    ESP_LOGI(TAG, "image staged: project=%s version=%s partition=%s", desc.project_name, desc.version,
             g_target->label);
    return 0;
}

void web_ota_slot_abort(void)
{
    if (!g_open)
    {
        return;
    }

    (void)esp_ota_abort(g_handle);
    g_open = false;
    ESP_LOGW(TAG, "upload aborted, running firmware untouched");
}

int web_ota_slot_apply(void)
{
    esp_err_t ret;

    if (g_target == NULL)
    {
        return -1;
    }

    ret = esp_ota_set_boot_partition(g_target);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "set boot partition failed: %s", esp_err_to_name(ret));
        return -2;
    }

    ESP_LOGI(TAG, "boot partition set to %s, reboot to take effect", g_target->label);
    return 0;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

static void web_ota_slot_copy_text(char *dst, const char *src, uint32_t size)
{
    if ((dst == NULL) || (size == 0U))
    {
        return;
    }

    if (src == NULL)
    {
        dst[0] = '\0';
        return;
    }

    strncpy(dst, src, size - 1U);
    dst[size - 1U] = '\0';
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
