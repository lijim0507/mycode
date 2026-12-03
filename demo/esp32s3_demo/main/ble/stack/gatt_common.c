/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#define TAG "GATT_COMMON"

#include <stdbool.h>

#include "esp_log.h"

#include "gatt_common.h"

#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "services/gatt/ble_svc_gatt.h"

#include "ble_log.h"
#include "heartbeat.h"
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

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/* 服务只能注册一次，重复调用直接返回 */
static bool g_services_registered;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 集中注册所有 GATT 服务
 *
 * 顺序决定手机端看到的服务排列：心跳 → 自动化 IO → 日志。
 * ble_svc_gatt_init() 必须最先调用，它注册的是 GATT 通用属性服务 0x1801。
 *
 * @return 0 成功, -1 某个服务注册失败
 */
int gatt_common_register_services(void)
{
    int rc;

    if (g_services_registered)
    {
        return 0;
    }

    g_services_registered = true;

    /* 通用属性服务 0x1801 不属于应用，必须最先注册 */
    ble_svc_gatt_init();

    rc = heartbeat_init();
    if (rc != 0)
    {
        ESP_LOGE(TAG, "heartbeat init failed: %d", rc);
        return -1;
    }

    rc = led_init();
    if (rc != 0)
    {
        ESP_LOGE(TAG, "led init failed: %d", rc);
        return -1;
    }

    rc = ble_log_init();
    if (rc != 0)
    {
        ESP_LOGE(TAG, "ble log init failed: %d", rc);
        return -1;
    }

    return 0;
}

/**
 * @brief 挂上协议栈 GATT 侧的注册回调
 */
void gatt_common_stack_config_init(void)
{
    ble_hs_cfg.gatts_register_cb = gatt_svr_register_cb;
}

/**
 * @brief GATT 属性注册回调，按属性类型打印日志
 *
 * @param ctxt 注册上下文，含属性类型与句柄
 * @param arg  注册时透传的参数，本实现未使用
 */
void gatt_svr_register_cb(struct ble_gatt_register_ctxt *ctxt, void *arg)
{
    char buf[BLE_UUID_STR_LEN];

    (void)arg;

    switch (ctxt->op)
    {
    case BLE_GATT_REGISTER_OP_SVC:
        ESP_LOGD(TAG, "registered service %s with handle=%d",
                 ble_uuid_to_str(ctxt->svc.svc_def->uuid, buf),
                 ctxt->svc.handle);
        break;

    case BLE_GATT_REGISTER_OP_CHR:
        ESP_LOGD(TAG, "registering characteristic %s with def_handle=%d val_handle=%d",
                 ble_uuid_to_str(ctxt->chr.chr_def->uuid, buf),
                 ctxt->chr.def_handle, ctxt->chr.val_handle);
        break;

    case BLE_GATT_REGISTER_OP_DSC:
        ESP_LOGD(TAG, "registering descriptor %s with handle=%d",
                 ble_uuid_to_str(ctxt->dsc.dsc_def->uuid, buf),
                 ctxt->dsc.handle);
        break;

    default:
        break;
    }
}

/**
 * @brief 订阅事件回调，把事件分发给各功能
 *
 * NimBLE 的订阅事件只有一个槽位，各功能在自己的 on_subscribe 里
 * 用特征句柄判断是不是发给自己的。
 *
 * @param event 由 GAP 事件回调转来的订阅事件
 */
void gatt_svr_subscribe_cb(struct ble_gap_event *event)
{
    ESP_LOGI(TAG, "subscribe event; conn_handle=%d attr_handle=%d notify=%d indicate=%d",
             event->subscribe.conn_handle, event->subscribe.attr_handle,
             event->subscribe.cur_notify, event->subscribe.cur_indicate);

    heartbeat_on_subscribe(event->subscribe.attr_handle,
                           event->subscribe.cur_indicate);

    ble_log_on_subscribe(event->subscribe.attr_handle,
                         event->subscribe.cur_notify);
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
