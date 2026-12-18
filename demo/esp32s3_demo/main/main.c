/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stddef.h>

#include "esp_log.h"

#include "os/os_task.h"

#include "ble.h"
#include "canif_demo.h"
#include "fct_demo.h"
#include "heartbeat.h"
#include "inmp441_demo.h"
#include "key_demo.h"
#include "web_ota.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/
#define APP_TAG             "APP"

#define APP_BLE_HOST_STACK  4096
#define APP_BLE_HOST_PRIO   5
#define APP_HB_STACK        4096
#define APP_HB_PRIO         5

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 应用入口
 */
void app_main(void)
{
    ESP_LOGI(APP_TAG, "esp32s3_demo start");

    if (fct_demo_start() != 0)
    {
        ESP_LOGE(APP_TAG, "fct_demo_start failed");
    }

    if (canif_demo_start() != 0)
    {
        ESP_LOGE(APP_TAG, "canif_demo_start failed");
    }

    if (key_demo_start() != 0)
    {
        ESP_LOGE(APP_TAG, "key_demo_start failed");
    }

    if (inmp441_demo_start() != 0)
    {
        ESP_LOGE(APP_TAG, "inmp441_demo_start failed");
    }

    /* 网页 OTA：起 SoftAP + HTTP，传完在页面上点"重启并升级"（默认自动重启） */
    if (web_ota_init(NULL) != 0)
    {
        ESP_LOGE(APP_TAG, "web_ota_init failed");
    }

    if (ble_init() != 0)
    {
        ESP_LOGE(APP_TAG, "ble_init failed");
        return;
    }

    /* 服务已注册完成，现在才启动协议栈宿主任务 */
    os_task_config_t ble_task_cfg = {
        .name = "NimBLE Host",
        .entry = ble_task,
        .arg = NULL,
        .stack_size = APP_BLE_HOST_STACK,
        .priority = APP_BLE_HOST_PRIO,
    };
    if (os_task_create(&ble_task_cfg) != EF_OK)
    {
        ESP_LOGE(APP_TAG, "create nimble host task failed");
        return;
    }

    os_task_config_t hb_task_cfg = {
        .name = "Heart Rate",
        .entry = heartbeat_task,
        .arg = NULL,
        .stack_size = APP_HB_STACK,
        .priority = APP_HB_PRIO,
    };
    if (os_task_create(&hb_task_cfg) != EF_OK)
    {
        ESP_LOGE(APP_TAG, "create heartbeat task failed");
    }
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
