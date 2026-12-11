/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/

#define TAG "WEB_OTA_FLASH"

#include "web_ota_flash.h"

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

static void web_ota_flash_copy_text(char *dst, const char *src, uint32_t size);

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

/**
 * @brief 记录运行版本并关闭回滚待确认态
 */
void web_ota_flash_confirm_boot(void)
{
    const esp_app_desc_t *desc = esp_app_get_description();
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_err_t ret;

    /* 读不到描述符时版本留空，不影响后续升级流程 */
    if (desc != NULL)
    {
        web_ota_flash_copy_text(g_running_version, desc->version, sizeof(g_running_version));
    }

    /* 初始化成功才清待确认态；失败则不标记，让 bootloader 回滚 */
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

/**
 * @brief 当前运行固件版本
 *
 * @return 静态字符串；未初始化时为空串
 */
const char *web_ota_flash_running_version(void)
{
    return g_running_version;
}

/**
 * @brief 打开一次写入：选中非运行槽并预擦除
 *
 * @param total 镜像总字节数
 * @return 0 成功, -1 已有会话 / 无 OTA 分区 / esp_ota_begin 失败
 */
int web_ota_flash_open(uint32_t total)
{
    esp_err_t ret;

    /* 单会话：上一次写入未收尾时拒绝新请求 */
    if (g_open)
    {
        ESP_LOGE(TAG, "another upload is in progress");
        return -1;
    }

    /* 选非运行槽：双 OTA 分区表下返回另一槽 */
    g_target = esp_ota_get_next_update_partition(NULL);
    if (g_target == NULL)
    {
        ESP_LOGE(TAG, "no OTA update partition (partition table needs two OTA app partitions)");
        return -1;
    }

    /* 预擦除并打开写入；容量不足或擦除失败时清目标指针，避免误 apply */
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

/**
 * @brief 顺序写入一块镜像数据
 *
 * @param p_data 数据首地址
 * @param len    字节数
 * @return 0 成功, -1 没有打开的会话或写 flash 失败
 */
int web_ota_flash_write(const void *p_data, uint32_t len)
{
    esp_err_t ret;

    /* 没有打开的会话时拒绝写入（调用顺序错误） */
    if (!g_open)
    {
        return -1;
    }

    /* 写失败只返回错误，半截数据由上层 abort 丢弃 */
    ret = esp_ota_write(g_handle, p_data, len);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "esp_ota_write failed: %s", esp_err_to_name(ret));
        return -1;
    }

    return 0;
}

/**
 * @brief 结束写入：校验镜像并读回描述符
 *
 * @param p_expected_project 允许的工程名；NULL 或空串 = 不校验
 * @param p_out              成功时回填镜像信息；可为 NULL
 * @return 0 成功, -1 校验失败, -2 工程名不匹配
 */
int web_ota_flash_finish(const char *p_expected_project, web_ota_flash_info_t *p_out)
{
    esp_app_desc_t desc;
    esp_err_t ret;

    /* 没收完就提交属于调用顺序错误 */
    if (!g_open)
    {
        return -1;
    }

    /* 校验并释放句柄：通过才可切槽，失败说明槽内容不可信 */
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

    /* 调用方不需要镜像信息时跳过填充 */
    if (p_out != NULL)
    {
        web_ota_flash_copy_text(p_out->version, desc.version, sizeof(p_out->version));
        web_ota_flash_copy_text(p_out->project, desc.project_name, sizeof(p_out->project));
        web_ota_flash_copy_text(p_out->partition, g_target->label, sizeof(p_out->partition));
    }

    ESP_LOGI(TAG, "image staged: project=%s version=%s partition=%s", desc.project_name, desc.version,
             g_target->label);
    return 0;
}

/**
 * @brief 放弃本次写入（幂等）
 */
void web_ota_flash_abort(void)
{
    /* 没有进行中的写入时幂等返回 */
    if (!g_open)
    {
        return;
    }

    /* 释放句柄；运行中的固件在另一槽，完全不受影响 */
    (void)esp_ota_abort(g_handle);
    g_open = false;
    ESP_LOGW(TAG, "upload aborted, running firmware untouched");
}

/**
 * @brief 把暂存槽设为下次启动分区（不重启）
 *
 * @return 0 成功, -1 没有暂存目标, -2 切槽失败
 */
int web_ota_flash_apply(void)
{
    esp_err_t ret;

    if (g_target == NULL)
    {
        return -1;
    }

    /* 只有通过校验的暂存槽才会走到这里 */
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

/**
 * @brief 把定长字段拷成 NUL 结尾字符串
 *
 * @param dst  目标缓冲
 * @param src  源字段
 * @param size 目标缓冲字节数
 */
static void web_ota_flash_copy_text(char *dst, const char *src, uint32_t size)
{
    /* 目标非法时直接返回，调用方保证缓冲有效 */
    if ((dst == NULL) || (size == 0U))
    {
        return;
    }

    /* 源为空按空串处理，避免野指针 */
    if (src == NULL)
    {
        dst[0] = '\0';
        return;
    }

    strncpy(dst, src, size - 1U);  /* esp_app_desc_t 字段不保证 NUL，截断后强制补 0 */
    dst[size - 1U] = '\0';
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
