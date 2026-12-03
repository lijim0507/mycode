/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#define TAG "HEARTBEAT"

#include "heartbeat.h"

#include "esp_log.h"
#include "esp_random.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "host/ble_gatt.h"
#include "host/ble_uuid.h"
#include "os/os_mbuf.h"

#include "ble_log.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/
static int heartbeat_chr_access(uint16_t conn_handle, uint16_t attr_handle,
                                struct ble_gatt_access_ctxt *ctxt, void *arg);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/* 模拟心率值，范围 60~80 */
static uint8_t heart_rate;

/* 特征值：第 2 字节在读取时填入当前心率 */
static uint8_t heart_rate_chr_val[2] = {0};

/* 特征句柄，协议栈注册后回写 */
static uint16_t heart_rate_chr_val_handle;

/* 连接与订阅状态，由 heartbeat_on_subscribe() 更新 */
static uint16_t heart_rate_chr_conn_handle = 0;
static bool     heart_rate_chr_conn_handle_inited = false;
static bool     heart_rate_ind_status = false;

/* 服务与特征 UUID：标准心率服务 0x180D 与心率测量特征 0x2A37 */
static const ble_uuid16_t g_heart_rate_svc_uuid = BLE_UUID16_INIT(0x180D);
static const ble_uuid16_t g_heart_rate_chr_uuid = BLE_UUID16_INIT(0x2A37);

/* 心跳服务：一个 READ | INDICATE 的特征 */
static const struct ble_gatt_svc_def g_heartbeat_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &g_heart_rate_svc_uuid.u,
        .characteristics =
            (struct ble_gatt_chr_def[]){
                {
                    .uuid       = &g_heart_rate_chr_uuid.u,
                    .access_cb  = heartbeat_chr_access,
                    .flags      = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_INDICATE,
                    .val_handle = &heart_rate_chr_val_handle,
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
 * @brief 初始化心跳服务：清零状态并把服务注册进 GATT
 *
 * @return 0 成功, -1 NimBLE 注册失败
 */
int heartbeat_init(void)
{
    int rc;

    /* 清零运行状态，重复调用时不会带着旧连接的订阅信息 */
    heart_rate = 0;
    heart_rate_chr_val[0] = 0;
    heart_rate_chr_val[1] = 0;
    heart_rate_chr_conn_handle = 0;
    heart_rate_chr_conn_handle_inited = false;
    heart_rate_ind_status = false;

    /* count 累加资源、add 追加服务表，两者都必须在宿主任务启动前调用 */
    rc = ble_gatts_count_cfg(g_heartbeat_svcs);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "heartbeat count cfg failed: %d", rc);
        return -1;
    }

    rc = ble_gatts_add_svcs(g_heartbeat_svcs);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "heartbeat add svcs failed: %d", rc);
        return -1;
    }

    return 0;
}

/**
 * @brief 刷新一次心率值，范围 60~80
 */
void heartbeat_update(void)
{
    heart_rate = 60 + (uint8_t)(esp_random() % 21);
}

/**
 * @brief 读取当前心率值
 *
 * @return 最近一次 heartbeat_update() 生成的心率值
 */
uint8_t heartbeat_get(void)
{
    return heart_rate;
}

/**
 * @brief 发送心跳指示
 *
 * 只有对端已订阅指示且记录过连接句柄时才真正发送。
 */
void heartbeat_send_indication(void)
{
    if (!heart_rate_ind_status || !heart_rate_chr_conn_handle_inited)
    {
        return;
    }

    ble_gatts_indicate(heart_rate_chr_conn_handle, heart_rate_chr_val_handle);
    BLE_LOG_D("HB", "indication sent, hr=%d", heart_rate);
}

/**
 * @brief CCCD 订阅变化时由 GATT 公共层转发
 *
 * @param attr_handle      发生变化的特征 value handle
 * @param indicate_enabled 对端是否已打开指示
 */
void heartbeat_on_subscribe(uint16_t attr_handle, bool indicate_enabled)
{
    if (attr_handle != heart_rate_chr_val_handle)
    {
        return;
    }

    heart_rate_chr_conn_handle_inited = true;
    heart_rate_ind_status = indicate_enabled;
}

/**
 * @brief 心率模拟任务，每秒刷新一次心率并在已订阅时发送指示
 *
 * @param param 未使用，为满足 xTaskCreate 的函数签名而保留
 */
void heartbeat_task(void *param)
{
    (void)param;

    ESP_LOGI(TAG, "heart rate task started");

    for (;;)
    {
        heartbeat_update();
        ESP_LOGI(TAG, "heart rate updated to %d", heartbeat_get());

        /* 同样的内容也往 BLE 日志通道发一份，验证持续日志链路 */
        BLE_LOG_I(TAG, "heart rate = %d", heartbeat_get());

        heartbeat_send_indication();

        vTaskDelay(pdMS_TO_TICKS(HEARTBEAT_TASK_PERIOD_MS));
    }
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief 心跳特征的访问回调
 *
 * 只处理读：把当前心率写进第 2 字节后返回 2 字节数据。
 *
 * @param conn_handle 发起访问的连接句柄
 * @param attr_handle 被访问的特征 value handle
 * @param ctxt        访问上下文
 * @param arg         未使用
 * @return 0 成功, 否则为 ATT 错误码
 */
static int heartbeat_chr_access(uint16_t conn_handle, uint16_t attr_handle,
                                struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    int rc;

    (void)attr_handle;
    (void)arg;

    switch (ctxt->op)
    {
    case BLE_GATT_ACCESS_OP_READ_CHR:
        heart_rate_chr_val[1] = heart_rate;

        rc = os_mbuf_append(ctxt->om, &heart_rate_chr_val,
                            sizeof(heart_rate_chr_val));
        return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;

    case BLE_GATT_ACCESS_OP_WRITE_CHR:
        /* 只读特征，写请求直接拒绝 */
        return BLE_ATT_ERR_WRITE_NOT_PERMITTED;

    default:
        return BLE_ATT_ERR_UNLIKELY;
    }
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
