/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/

#define TAG "WEB_OTA"

#include "web_ota.h"

#include <stdbool.h>

#include "esp_log.h"
#include "nvs_flash.h"

#include "web_ota_ap.h"
#include "web_ota_http.h"
#include "web_ota_flash.h"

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

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/** @brief 是否已初始化。 */
static bool g_initialized;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 初始化网页 OTA：NVS → SoftAP → HTTP 服务 → 回滚确认
 *
 * @param config 初始化配置；NULL 使用全部默认值
 * @return 0 成功, -1 NVS 或 SoftAP 启动失败, -2 HTTP 服务启动失败
 */
int web_ota_init(const web_ota_config_t *config)
{
    /* 配置缺省值：config 为 NULL 时全部生效，传了则只覆盖非 NULL 字段 */
    const char *p_ssid = NULL;
    const char *p_password = NULL;
    const char *p_project = WEB_OTA_DEFAULT_PROJECT;
    uint16_t port = 0U;
    bool reboot_after_apply = true;
    esp_err_t ret;

    /* 单例模块：重复初始化直接返回，init/deinit 必须可重复调用 */
    if (g_initialized)
    {
        ESP_LOGW(TAG, "already initialized");
        return 0;
    }

    /* 未传配置即全部用默认值；传了则逐项替换 */
    if (config != NULL)
    {
        p_ssid = config->ap_ssid;
        p_password = config->ap_password;
        port = config->http_port;
        reboot_after_apply = config->reboot_after_apply;

        /* NULL 表示沿用默认工程名；空串由 flash 层解释为不校验 */
        if (config->expected_project_name != NULL)
        {
            p_project = config->expected_project_name;
        }
    }

    /* WiFi 协议栈依赖 NVS */
    ret = nvs_flash_init();
    /* 首次上电或固件更换导致 NVS 布局不兼容：擦除重建一次 */
    if ((ret == ESP_ERR_NVS_NO_FREE_PAGES) || (ret == ESP_ERR_NVS_NEW_VERSION_FOUND))
    {
        ESP_LOGW(TAG, "nvs init failed (%d), erase and retry", ret);
        (void)nvs_flash_erase();
        ret = nvs_flash_init();
    }
    /* NVS 不可用时 WiFi 协议栈无法工作，初始化到此失败 */
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "nvs init failed: %s", esp_err_to_name(ret));
        return -1;
    }

    /* AP 起不来页面就不可达，直接判初始化失败 */
    if (web_ota_ap_start(p_ssid, p_password) != 0)
    {
        ESP_LOGE(TAG, "softap start failed");
        return -1;
    }

    /* HTTP 失败时回滚已启动的 AP，避免留下半初始化状态 */
    if (web_ota_http_start(port, p_project, reboot_after_apply) != 0)
    {
        ESP_LOGE(TAG, "http start failed");
        web_ota_ap_stop();
        return -2;
    }

    /* 整套服务起来了才算本次启动健康；放在最后，失败时让 bootloader 回滚 */
    web_ota_flash_confirm_boot();

    g_initialized = true;
    ESP_LOGI(TAG, "web ota ready: join \"%s\", open http://%s/ota", web_ota_ap_get_ssid(), web_ota_ap_get_ip());
    return 0;
}

/**
 * @brief 停止 HTTP 服务与 SoftAP，并丢弃未完成的上传
 */
void web_ota_deinit(void)
{
    /* 未初始化时没有资源可释放，保持幂等 */
    if (!g_initialized)
    {
        return;
    }

    web_ota_http_stop();
    web_ota_ap_stop();
    web_ota_flash_abort();

    g_initialized = false;
    ESP_LOGI(TAG, "deinitialized");
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
