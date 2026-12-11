/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/

#define TAG "WEB_OTA"

#include "web_ota.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "nvs_flash.h"

#include "web_ota_ap.h"
#include "web_ota_http.h"
#include "web_ota_slot.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/** @brief 默认期望工程名（本 demo 的工程名）。 */
#define WEB_OTA_DEFAULT_PROJECT     "esp32s3_demo"

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

/**
 * @brief 上传受理：打开非运行槽，进入 RECEIVING
 *
 * @param total 本次镜像总字节数
 * @return 0 受理, -1 拒绝
 */
static int web_ota_on_begin(uint32_t total);

/**
 * @brief 写入一块镜像数据
 *
 * @param p_data 数据首地址
 * @param len    字节数
 * @return 0 成功, -1 失败（已中止本次写入）
 */
static int web_ota_on_write(const void *p_data, uint32_t len);

/**
 * @brief 收完：校验并暂存，进入 STAGED
 *
 * @return 0 成功, -1 镜像被拒
 */
static int web_ota_on_finish(void);

/**
 * @brief 上传中断：丢弃半截数据
 */
static void web_ota_on_abort(void);

/**
 * @brief 组装状态 JSON
 *
 * @param p_buf 输出缓冲
 * @param size  缓冲字节数
 */
static void web_ota_status_json(char *p_buf, uint32_t size);

/**
 * @brief 切换启动槽并决定是否重启
 *
 * @param p_reboot 输出：调用方是否应自动重启
 * @return 0 成功, 非 0 失败
 */
static int web_ota_on_apply(bool *p_reboot);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/** @brief 是否已初始化。 */
static bool g_initialized;

/** @brief 上传状态机。 */
static web_ota_state_t g_state;

/** @brief 已接收字节数。 */
static uint32_t g_received;

/** @brief 本次声明总字节数。 */
static uint32_t g_total;

/** @brief 期望的镜像是哪个工程。 */
static char g_expected_project[WEB_OTA_TEXT_MAX];

/** @brief apply 后是否自动重启。 */
static bool g_reboot_after_apply;

/** @brief 已暂存镜像的信息。 */
static web_ota_slot_info_t g_info;

/** @brief HTTP 层回调表。 */
static const web_ota_http_cb_t g_http_cb =
{
    .on_begin = web_ota_on_begin,
    .on_write = web_ota_on_write,
    .on_finish = web_ota_on_finish,
    .on_abort = web_ota_on_abort,
    .on_status_json = web_ota_status_json,
    .on_apply = web_ota_on_apply,
};

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

int web_ota_init(const web_ota_config_t *config)
{
    const char *p_ssid = NULL;
    const char *p_password = NULL;
    const char *p_project = WEB_OTA_DEFAULT_PROJECT;
    uint16_t port = 0U;
    esp_err_t ret;

    if (g_initialized)
    {
        ESP_LOGW(TAG, "already initialized");
        return 0;
    }

    if (config != NULL)
    {
        p_ssid = config->ap_ssid;
        p_password = config->ap_password;
        port = config->http_port;

        if (config->expected_project_name != NULL)
        {
            p_project = config->expected_project_name;
        }

        /* 只有显式传配置时该字段才生效；传 NULL 时按"自动重启"处理 */
        g_reboot_after_apply = config->reboot_after_apply;
    }
    else
    {
        g_reboot_after_apply = true;
    }

    strncpy(g_expected_project, p_project, sizeof(g_expected_project) - 1U);
    g_expected_project[sizeof(g_expected_project) - 1U] = '\0';

    g_state = WEB_OTA_STATE_IDLE;
    g_received = 0U;
    g_total = 0U;
    memset(&g_info, 0, sizeof(g_info));

    /* WiFi 协议栈依赖 NVS */
    ret = nvs_flash_init();
    if ((ret == ESP_ERR_NVS_NO_FREE_PAGES) || (ret == ESP_ERR_NVS_NEW_VERSION_FOUND))
    {
        ESP_LOGW(TAG, "nvs init failed (%d), erase and retry", ret);
        (void)nvs_flash_erase();
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "nvs init failed: %s", esp_err_to_name(ret));
        return -1;
    }

    if (web_ota_ap_start(p_ssid, p_password) != 0)
    {
        ESP_LOGE(TAG, "softap start failed");
        return -1;
    }

    if (web_ota_http_start(port, &g_http_cb) != 0)
    {
        ESP_LOGE(TAG, "http start failed");
        web_ota_ap_stop();
        return -2;
    }

    /* 整套服务起来了才算本次启动健康；放在最后，失败时让 bootloader 回滚 */
    web_ota_slot_confirm_boot();

    g_initialized = true;
    ESP_LOGI(TAG, "web ota ready: join \"%s\", open http://%s/upgrade", web_ota_ap_get_ssid(), web_ota_ap_get_ip());
    return 0;
}

void web_ota_deinit(void)
{
    if (!g_initialized)
    {
        return;
    }

    web_ota_http_stop();
    web_ota_ap_stop();
    web_ota_slot_abort();

    g_initialized = false;
    g_state = WEB_OTA_STATE_IDLE;
    g_received = 0U;
    g_total = 0U;
    ESP_LOGI(TAG, "deinitialized");
}

int web_ota_apply(void)
{
    if (g_state != WEB_OTA_STATE_STAGED)
    {
        ESP_LOGW(TAG, "apply rejected: no staged image");
        return -1;
    }

    if (web_ota_slot_apply() != 0)
    {
        return -2;
    }

    /* 已切换启动槽：复位后新固件生效，本状态机回到空闲 */
    g_state = WEB_OTA_STATE_IDLE;
    g_received = 0U;
    g_total = 0U;
    return 0;
}

void web_ota_get_status(web_ota_status_t *out)
{
    if (out == NULL)
    {
        return;
    }

    memset(out, 0, sizeof(*out));
    out->state = g_state;
    out->received = g_received;
    out->total = g_total;

    strncpy(out->running_version, web_ota_slot_running_version(), sizeof(out->running_version) - 1U);
    strncpy(out->new_version, g_info.version, sizeof(out->new_version) - 1U);
    strncpy(out->project, g_info.project, sizeof(out->project) - 1U);
    strncpy(out->partition, g_info.partition, sizeof(out->partition) - 1U);
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

static int web_ota_on_begin(uint32_t total)
{
    if (g_state == WEB_OTA_STATE_RECEIVING)
    {
        ESP_LOGW(TAG, "begin rejected: upload already in progress");
        return -1;
    }

    if (total == 0U)
    {
        ESP_LOGW(TAG, "begin rejected: empty body");
        return -1;
    }

    if (web_ota_slot_open(total) != 0)
    {
        g_state = WEB_OTA_STATE_ERROR;
        return -1;
    }

    memset(&g_info, 0, sizeof(g_info));
    g_received = 0U;
    g_total = total;
    g_state = WEB_OTA_STATE_RECEIVING;
    ESP_LOGI(TAG, "upload accepted: %u bytes", (unsigned)total);
    return 0;
}

static int web_ota_on_write(const void *p_data, uint32_t len)
{
    if (g_state != WEB_OTA_STATE_RECEIVING)
    {
        return -1;
    }

    if (web_ota_slot_write(p_data, len) != 0)
    {
        web_ota_slot_abort();
        g_state = WEB_OTA_STATE_ERROR;
        g_received = 0U;
        g_total = 0U;
        return -1;
    }

    g_received += len;
    return 0;
}

static int web_ota_on_finish(void)
{
    if (g_state != WEB_OTA_STATE_RECEIVING)
    {
        return -1;
    }

    if (web_ota_slot_finish(g_expected_project, &g_info) != 0)
    {
        g_state = WEB_OTA_STATE_ERROR;
        g_received = 0U;
        g_total = 0U;
        return -1;
    }

    g_state = WEB_OTA_STATE_STAGED;
    ESP_LOGI(TAG, "staged: project=%s version=%s partition=%s (waiting for apply)", g_info.project,
             g_info.version, g_info.partition);
    return 0;
}

static void web_ota_on_abort(void)
{
    if (g_state != WEB_OTA_STATE_RECEIVING)
    {
        return;
    }

    web_ota_slot_abort();
    g_state = WEB_OTA_STATE_IDLE;
    g_received = 0U;
    g_total = 0U;
    memset(&g_info, 0, sizeof(g_info));
    ESP_LOGW(TAG, "upload aborted, running firmware untouched");
}

static void web_ota_status_json(char *p_buf, uint32_t size)
{
    if ((p_buf == NULL) || (size == 0U))
    {
        return;
    }

    (void)snprintf(p_buf, size,
                   "{\"state\":%u,\"received\":%u,\"total\":%u,\"running\":\"%s\",\"new\":\"%s\","
                   "\"project\":\"%s\",\"partition\":\"%s\"}",
                   (unsigned)g_state, (unsigned)g_received, (unsigned)g_total, web_ota_slot_running_version(),
                   g_info.version, g_info.project, g_info.partition);
}

static int web_ota_on_apply(bool *p_reboot)
{
    int rc;

    if (p_reboot == NULL)
    {
        return -1;
    }

    rc = web_ota_apply();
    if (rc != 0)
    {
        return rc;
    }

    *p_reboot = g_reboot_after_apply;
    return 0;
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
