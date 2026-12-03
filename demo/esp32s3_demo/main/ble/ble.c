/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#define TAG "BLE"

#include "ble.h"

#include "esp_log.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "host/ble_hs.h"
#include "nimble/nimble_port.h"

#include "gap.h"
#include "gatt_common.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

/* NimBLE 的 store 配置初始化没有公开声明，按官方示例自行声明 */
void ble_store_config_init(void);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 初始化 BLE：协议栈、GAP 服务与全部 GATT 服务
 *
 * 一次调用完成全部初始化，顺序不能变：NVS → 协议栈 → host 回调 →
 * GAP 服务 → GATT 服务。返回后协议栈已就绪但还没开始广播，调用方
 * 接着创建 ble_task() 即可。
 *
 * @return 0 成功, -1 NVS 或 GAP 初始化失败, -2 协议栈或服务注册失败
 */
int ble_init(void)
{
    esp_err_t ret;
    int rc;

    /* BLE 协议栈依赖 NVS 保存配置 */
    ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_LOGW(TAG, "nvs init failed (%d), erase and retry", ret);
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "nvs init failed: %d", ret);
        return -1;
    }

    ret = nimble_port_init();
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "nimble init failed: %d", ret);
        return -2;
    }

    /* GAP 与 GATT 各自挂自己的协议栈回调 */
    gap_stack_config_init();
    gatt_common_stack_config_init();

    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_store_config_init();

#if CONFIG_BT_NIMBLE_GAP_SERVICE
    rc = gap_init();
    if (rc != 0)
    {
        ESP_LOGE(TAG, "gap init failed: %d", rc);
        return -1;
    }
#endif

    /* 心跳、LED、日志三个服务在 gatt_common 里按固定顺序注册 */
    rc = gatt_common_register_services();
    if (rc != 0)
    {
        ESP_LOGE(TAG, "register services failed: %d", rc);
        return -2;
    }

    return 0;
}

/**
 * @brief 协议栈宿主任务，内部进入 nimble_port_run() 后不再返回
 *
 * @param param 未使用，为满足 xTaskCreate 的函数签名而保留
 */
void ble_task(void *param)
{
    (void)param;

    ESP_LOGI(TAG, "nimble host task started");

    /* 不返回，直到有人调用 nimble_port_stop() */
    nimble_port_run();

    vTaskDelete(NULL);
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
