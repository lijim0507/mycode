/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#define TAG "LED"

#include "led.h"

#include "esp_log.h"

#include "host/ble_gatt.h"
#include "host/ble_uuid.h"

#include "ble_log.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* 点灯用的 GPIO，外接普通发光二极管。高电平点亮；
   若实际电路是低电平点亮，把 led_on()/led_off() 的电平对调。
   ESP32-S3 可用范围 0~48，避开 GPIO33~37（接 octal PSRAM/Flash 时不可用）。 */
#ifndef BLINK_GPIO
#define BLINK_GPIO              8
#endif

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/
static int led_chr_access(uint16_t conn_handle, uint16_t attr_handle,
                          struct ble_gatt_access_ctxt *ctxt, void *arg);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/* 当前 LED 状态，0 表示灭 */
static uint8_t led_state;

/* 特征句柄，协议栈注册后回写 */
static uint16_t led_chr_val_handle;

/* 服务与特征 UUID：标准自动化 IO 服务 0x1815，特征是自定义 128 位 */
static const ble_uuid16_t  g_auto_io_svc_uuid = BLE_UUID16_INIT(0x1815);
static const ble_uuid128_t g_led_chr_uuid =
    BLE_UUID128_INIT(0x23, 0xd1, 0xbc, 0xea, 0x5f, 0x78, 0x23, 0x15, 0xde, 0xef,
                     0x12, 0x12, 0x25, 0x15, 0x00, 0x00);

/* LED 服务：一个只写的特征，写 1 开灯、写 0 关灯 */
static const struct ble_gatt_svc_def g_led_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &g_auto_io_svc_uuid.u,
        .characteristics =
            (struct ble_gatt_chr_def[]){
                {
                    .uuid       = &g_led_chr_uuid.u,
                    .access_cb  = led_chr_access,
                    .flags      = BLE_GATT_CHR_F_WRITE,
                    .val_handle = &led_chr_val_handle,
                },
                {
                    0, /* 本服务特征结束 */
                },
            },
    },
    {
        0, /* 服务表结束 */
    },
};

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 初始化 LED：配置 GPIO，并把 LED 服务注册进 GATT
 *
 * 必须在宿主任务启动前调用（服务表在 host 启动时才编译成属性表）。
 *
 * @return 0 成功, -1 NimBLE 注册失败
 */
int led_init(void)
{
    int rc;

    /* 先配硬件，上电默认熄灭 */
    gpio_reset_pin(BLINK_GPIO);
    gpio_set_direction(BLINK_GPIO, GPIO_MODE_OUTPUT);
    led_off();
    led_state = false;

    ESP_LOGI(TAG, "led on gpio %d", BLINK_GPIO);

    /* count 累加资源、add 追加服务表 */
    rc = ble_gatts_count_cfg(g_led_svcs);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "led count cfg failed: %d", rc);
        return -1;
    }

    rc = ble_gatts_add_svcs(g_led_svcs);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "led add svcs failed: %d", rc);
        return -1;
    }

    return 0;
}

/**
 * @brief 读取当前 LED 状态
 *
 * @return 0 表示灭，非 0 表示亮
 */
uint8_t get_led_state(void) { return led_state; }

/**
 * @brief 点亮 LED（拉高 GPIO）
 */
void led_on(void)
{
    gpio_set_level(BLINK_GPIO, true);
    led_state = true;
}

/**
 * @brief 熄灭 LED（拉低 GPIO）
 */
void led_off(void)
{
    gpio_set_level(BLINK_GPIO, false);
    led_state = false;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief LED 特征的写回调：长度必须为 1，非 0 开灯、0 关灯
 *
 * @param conn_handle 连接句柄
 * @param attr_handle 特征 value handle
 * @param ctxt        访问上下文
 * @param arg         未使用
 * @return 0 成功, 否则为 ATT 错误码
 */
static int led_chr_access(uint16_t conn_handle, uint16_t attr_handle,
                          struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;

    switch (ctxt->op)
    {
    case BLE_GATT_ACCESS_OP_WRITE_CHR:
        if (ctxt->om->om_len != 1)
        {
            ESP_LOGE(TAG, "led write len invalid: %d", ctxt->om->om_len);
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }

        if (ctxt->om->om_data[0])
        {
            led_on();
            BLE_LOG_I(TAG, "led on");
        }
        else
        {
            led_off();
            BLE_LOG_I(TAG, "led off");
        }
        return 0;

    case BLE_GATT_ACCESS_OP_READ_CHR:
        return BLE_ATT_ERR_READ_NOT_PERMITTED;

    default:
        return BLE_ATT_ERR_UNLIKELY;
    }
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
