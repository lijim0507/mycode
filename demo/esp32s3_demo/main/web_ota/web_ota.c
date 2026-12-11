/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/

#define TAG "WEB_OTA"

#include "web_ota.h"

#include <stdbool.h>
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

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/** @brief 是否已初始化。 */
static bool g_initialized;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

int web_ota_init(const web_ota_config_t *config)
{
    const char *p_ssid = NULL;
    const char *p_password = NULL;
    const char *p_project = WEB_OTA_DEFAULT_PROJECT;
    uint16_t port = 0U;
    bool reboot_after_apply = true;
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
        reboot_after_apply = config->reboot_after_apply;

        if (config->expected_project_name != NULL)
        {
            p_project = config->expected_project_name;
        }
    }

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

    if (web_ota_http_start(port, p_project, reboot_after_apply) != 0)
    {
        ESP_LOGE(TAG, "http start failed");
        web_ota_ap_stop();
        return -2;
    }

    /* 整套服务起来了才算本次启动健康；放在最后，失败时让 bootloader 回滚 */
    web_ota_slot_confirm_boot();

    g_initialized = true;
    ESP_LOGI(TAG, "web ota ready: join \"%s\", open http://%s/ota", web_ota_ap_get_ssid(), web_ota_ap_get_ip());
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
    ESP_LOGI(TAG, "deinitialized");
}

int web_ota_apply(void)
{
    return web_ota_http_apply();
}

void web_ota_get_status(web_ota_status_t *out)
{
    web_ota_http_get_status(out);
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
