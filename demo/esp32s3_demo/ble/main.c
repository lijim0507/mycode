/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "ble.h"
#include "common.h"
#include "gap.h"
#include "gatt_svc.h"
#include "heart_rate.h"
#include "led.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/
static void nimble_host_config_init(void);
static void nimble_host_task(void *param);
static void heart_rate_task(void *param);

/* NimBLE 的 store 配置初始化没有公开声明，按官方示例自行声明 */
void ble_store_config_init(void);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 启动 BLE 示例：初始化 LED、协议栈、GAP/GATT 服务并创建任务
 *
 * 顺序是固定的：NVS 与协议栈必须先起来，GAP/GATT 服务在宿主任务启动前
 * 注册完成，最后才创建宿主任务和心率模拟任务。
 */
void ble_demo_start(void) {
    /* Local variables */
    int rc = 0;
    esp_err_t ret;

    /* LED initialization */
    led_init();

    /*
     * NVS flash initialization
     * Dependency of BLE stack to store configurations
     */
    ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "failed to initialize nvs flash, error code: %d ", ret);
        return;
    }

    /* NimBLE stack initialization */
    ret = nimble_port_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "failed to initialize nimble stack, error code: %d ",
                 ret);
        return;
    }

#if CONFIG_BT_NIMBLE_GAP_SERVICE
    /* GAP service initialization */
    rc = gap_init();
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to initialize GAP service, error code: %d", rc);
        return;
    }
#endif

    /* GATT server initialization */
    rc = gatt_svc_init();
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to initialize GATT server, error code: %d", rc);
        return;
    }

    /* NimBLE host configuration initialization */
    nimble_host_config_init();

    /* Start NimBLE host task thread and return */
    xTaskCreate(nimble_host_task, "NimBLE Host", 4*1024, NULL, 5, NULL);
    xTaskCreate(heart_rate_task, "Heart Rate", 4*1024, NULL, 5, NULL);
    return;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief 挂上协议栈的全局回调
 *
 * GAP 与 GATT 各自的回调由各自文件负责挂上，这里只补存储状态回调，
 * 并初始化 NimBLE 的存储配置。
 */
static void nimble_host_config_init(void) {
    /* GAP 与 GATT 各自的协议栈回调由各自文件挂上 */
    gap_stack_config_init();
    gatt_stack_config_init();

    /* 存储相关回调 */
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;

    /* Store host configuration */
    ble_store_config_init();
}

/**
 * @brief 协议栈宿主任务，内部进入 nimble_port_run() 后不再返回
 *
 * @param param 未使用，为满足 xTaskCreate 的函数签名而保留
 */
static void nimble_host_task(void *param) {
    /* Task entry log */
    ESP_LOGI(TAG, "nimble host task has been started!");

    /* This function won't return until nimble_port_stop() is executed */
    nimble_port_run();

    /* Clean up at exit */
    vTaskDelete(NULL);
}

/**
 * @brief 心率模拟任务，每秒更新一次心率并在已订阅时发送指示
 *
 * @param param 未使用，为满足 xTaskCreate 的函数签名而保留
 */
static void heart_rate_task(void *param) {
    /* Task entry log */
    ESP_LOGI(TAG, "heart rate task has been started!");

    /* Loop forever */
    while (1) {
        /* Update heart rate value every 1 second */
        update_heart_rate();
        ESP_LOGI(TAG, "heart rate updated to %d", get_heart_rate());

        /* Send heart rate indication if enabled */
        send_heart_rate_indication();

        /* Sleep */
        vTaskDelay(HEART_RATE_TASK_PERIOD);
    }

    /* Clean up at exit */
    vTaskDelete(NULL);
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
