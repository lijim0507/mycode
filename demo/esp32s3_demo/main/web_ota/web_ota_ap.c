/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/

#define TAG "WEB_OTA_AP"

#include "web_ota_ap.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"

#include "web_ota.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/** @brief AP 信道（1..13）。 */
#define WEB_OTA_AP_CHANNEL          (1)

/** @brief AP 允许同时连接的客户端数：一台操作 PC + 一台备用。 */
#define WEB_OTA_AP_MAX_STA          (2)

/** @brief SSID 缓冲长度（协议上限 32 + NUL）。 */
#define WEB_OTA_AP_SSID_MAX         (33)

/** @brief IP 文本缓冲长度（"255.255.255.255" + NUL）。 */
#define WEB_OTA_AP_IP_MAX           (16)

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

/**
 * @brief 用默认前缀 + MAC 末 2 字节拼 AP 名称
 *
 * @param p_out 输出缓冲，容量须 >= WEB_OTA_AP_SSID_MAX
 */
static void web_ota_ap_build_default_ssid(char *p_out);

/**
 * @brief 读取 SoftAP 的 IP 文本，失败时保留默认地址
 */
static void web_ota_ap_refresh_ip(void);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/** @brief 默认 WiFi AP netif。 */
static esp_netif_t *g_netif;

/** @brief AP 是否已启动。 */
static bool g_started;

/** @brief 当前 AP 名称。 */
static char g_ssid[WEB_OTA_AP_SSID_MAX];

/** @brief 当前 AP 地址文本。 */
static char g_ip[WEB_OTA_AP_IP_MAX];

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

int web_ota_ap_start(const char *p_ssid, const char *p_password)
{
    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    wifi_config_t wifi_config;
    const char *p_name = p_ssid;
    const char *p_pass = (p_password != NULL) ? p_password : WEB_OTA_DEFAULT_PASSWORD;
    uint32_t name_len;
    esp_err_t ret;

    if (g_started)
    {
        return 0;
    }

    if ((p_name == NULL) || (p_name[0] == '\0'))
    {
        web_ota_ap_build_default_ssid(g_ssid);
        p_name = g_ssid;
    }
    else
    {
        strncpy(g_ssid, p_name, sizeof(g_ssid) - 1U);
        g_ssid[sizeof(g_ssid) - 1U] = '\0';
        p_name = g_ssid;
    }

    ret = esp_netif_init();
    if ((ret != ESP_OK) && (ret != ESP_ERR_INVALID_STATE))
    {
        ESP_LOGE(TAG, "esp_netif_init failed: %s", esp_err_to_name(ret));
        return -1;
    }

    ret = esp_event_loop_create_default();
    if ((ret != ESP_OK) && (ret != ESP_ERR_INVALID_STATE))
    {
        ESP_LOGE(TAG, "create event loop failed: %s", esp_err_to_name(ret));
        return -1;
    }

    g_netif = esp_netif_create_default_wifi_ap();
    if (g_netif == NULL)
    {
        ESP_LOGE(TAG, "create default wifi ap failed");
        return -1;
    }

    ret = esp_wifi_init(&init_config);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "esp_wifi_init failed: %s", esp_err_to_name(ret));
        esp_netif_destroy_default_wifi(g_netif);
        g_netif = NULL;
        return -1;
    }

    ret = esp_wifi_set_mode(WIFI_MODE_AP);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "set wifi mode failed: %s", esp_err_to_name(ret));
        (void)esp_wifi_deinit();
        esp_netif_destroy_default_wifi(g_netif);
        g_netif = NULL;
        return -1;
    }

    memset(&wifi_config, 0, sizeof(wifi_config));
    name_len = (uint32_t)strlen(p_name);
    if (name_len > sizeof(wifi_config.ap.ssid))
    {
        name_len = sizeof(wifi_config.ap.ssid);
    }
    memcpy(wifi_config.ap.ssid, p_name, name_len);
    wifi_config.ap.ssid_len = (uint8_t)name_len;
    wifi_config.ap.channel = WEB_OTA_AP_CHANNEL;
    wifi_config.ap.max_connection = WEB_OTA_AP_MAX_STA;

    /* 口令为空即开放网络；WPA2-PSK 要求 8..63 字节，短口令直接判非法 */
    if ((p_pass != NULL) && (p_pass[0] != '\0'))
    {
        if ((strlen(p_pass) < 8U) || (strlen(p_pass) > 63U))
        {
            ESP_LOGE(TAG, "ap password length must be 8..63");
            (void)esp_wifi_deinit();
            esp_netif_destroy_default_wifi(g_netif);
            g_netif = NULL;
            return -1;
        }

        strncpy((char *)wifi_config.ap.password, p_pass, sizeof(wifi_config.ap.password));
        wifi_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    }
    else
    {
        wifi_config.ap.authmode = WIFI_AUTH_OPEN;
    }

    ret = esp_wifi_set_config(WIFI_IF_AP, &wifi_config);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "set wifi config failed: %s", esp_err_to_name(ret));
        (void)esp_wifi_deinit();
        esp_netif_destroy_default_wifi(g_netif);
        g_netif = NULL;
        return -1;
    }

    ret = esp_wifi_start();
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "esp_wifi_start failed: %s", esp_err_to_name(ret));
        (void)esp_wifi_deinit();
        esp_netif_destroy_default_wifi(g_netif);
        g_netif = NULL;
        return -1;
    }

    g_started = true;
    web_ota_ap_refresh_ip();
    ESP_LOGI(TAG, "softap up: ssid=\"%s\" ip=%s", g_ssid, g_ip);

    return 0;
}

void web_ota_ap_stop(void)
{
    if (!g_started)
    {
        return;
    }

    (void)esp_wifi_stop();
    (void)esp_wifi_deinit();
    if (g_netif != NULL)
    {
        esp_netif_destroy_default_wifi(g_netif);
        g_netif = NULL;
    }

    g_started = false;
    g_ssid[0] = '\0';
    g_ip[0] = '\0';
    ESP_LOGI(TAG, "softap stopped");
}

const char *web_ota_ap_get_ssid(void)
{
    return g_ssid;
}

const char *web_ota_ap_get_ip(void)
{
    return g_ip;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

static void web_ota_ap_build_default_ssid(char *p_out)
{
    uint8_t mac[6] = { 0 };
    esp_err_t ret;

    ret = esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    if (ret != ESP_OK)
    {
        ESP_LOGW(TAG, "read mac failed: %s", esp_err_to_name(ret));
    }

    /* 前缀 + MAC 末 2 字节：多台设备同场时 SSID 不撞名 */
    (void)snprintf(p_out, WEB_OTA_AP_SSID_MAX, "%s%02X%02X", WEB_OTA_DEFAULT_SSID_PREFIX, mac[4], mac[5]);
}

static void web_ota_ap_refresh_ip(void)
{
    esp_netif_ip_info_t ip_info;

    strncpy(g_ip, "192.168.4.1", sizeof(g_ip) - 1U);
    g_ip[sizeof(g_ip) - 1U] = '\0';

    if ((g_netif != NULL) && (esp_netif_get_ip_info(g_netif, &ip_info) == ESP_OK) && (ip_info.ip.addr != 0U))
    {
        (void)snprintf(g_ip, sizeof(g_ip), IPSTR, IP2STR(&ip_info.ip));
    }
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
