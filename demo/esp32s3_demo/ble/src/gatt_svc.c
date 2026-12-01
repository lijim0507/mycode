/*
 * SPDX-FileCopyrightText: 2024-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "gatt_svc.h"
#include "common.h"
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
static int heart_rate_chr_access(uint16_t conn_handle, uint16_t attr_handle,
                                 struct ble_gatt_access_ctxt *ctxt, void *arg);
static int led_chr_access(uint16_t conn_handle, uint16_t attr_handle,
                          struct ble_gatt_access_ctxt *ctxt, void *arg);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/* ==========================================================================
 * 服务一：心跳 0x180D
 * ========================================================================== */

static const ble_uuid16_t heart_rate_svc_uuid = BLE_UUID16_INIT(0x180D);

/* --------------------------------------------------------------------------
 * 特征：心跳测量 0x2A37（READ | INDICATE，值 2 字节）
 * -------------------------------------------------------------------------- */

static const ble_uuid16_t heart_rate_chr_uuid = BLE_UUID16_INIT(0x2A37);

/* 特征值：第 2 字节在读取时填入当前心率 */
static uint8_t heart_rate_chr_val[2] = {0};

/* 特征句柄，协议栈注册后回写 */
static uint16_t heart_rate_chr_val_handle;

/* 连接与订阅状态，由 gatt_svr_subscribe_cb() 更新 */
static uint16_t heart_rate_chr_conn_handle = 0;
static bool     heart_rate_chr_conn_handle_inited = false;
static bool     heart_rate_ind_status = false;

/* ==========================================================================
 * 服务二：自动化 IO 0x1815
 * ========================================================================== */

static const ble_uuid16_t auto_io_svc_uuid = BLE_UUID16_INIT(0x1815);

/* --------------------------------------------------------------------------
 * 特征：LED（WRITE，自定义 128 位 UUID，写 1 开灯、写 0 关灯）
 * -------------------------------------------------------------------------- */

static const ble_uuid128_t led_chr_uuid =
    BLE_UUID128_INIT(0x23, 0xd1, 0xbc, 0xea, 0x5f, 0x78, 0x23, 0x15, 0xde, 0xef,
                     0x12, 0x12, 0x25, 0x15, 0x00, 0x00);

/* 特征句柄，协议栈注册后回写 */
static uint16_t led_chr_val_handle;

/* ==========================================================================
 * GATT 服务表
 * ========================================================================== */

/* 注册前由 gatt_svc_init() 提交给协议栈 */
static const struct ble_gatt_svc_def gatt_svr_svcs[] = {

    /* ======================================================================
     * 服务一：心跳 0x180D
     * ====================================================================== */
    {.type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = &heart_rate_svc_uuid.u,
     .characteristics =
         (struct ble_gatt_chr_def[]){
             /* ---- 特征：心跳测量 0x2A37，READ | INDICATE ---- */
             {
                 .uuid = &heart_rate_chr_uuid.u,
                 .access_cb = heart_rate_chr_access,
                 .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_INDICATE,
                 .val_handle = &heart_rate_chr_val_handle,
             },
             {
                 0, /* 本服务特征结束 */
             },
         }},

    /* ======================================================================
     * 服务二：自动化 IO 0x1815
     * ====================================================================== */
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &auto_io_svc_uuid.u,
        .characteristics =
            (struct ble_gatt_chr_def[]){
                /* ---- 特征：LED，WRITE，写 1 开灯、写 0 关灯 ---- */
                {
                    .uuid = &led_chr_uuid.u,
                    .access_cb = led_chr_access,
                    .flags = BLE_GATT_CHR_F_WRITE,
                    .val_handle = &led_chr_val_handle,
                },
                {
                    0, /* 本服务特征结束 */
                },
            },
    },

    /* ======================================================================
     * 服务表结束
     * ====================================================================== */
    {
        0,
    },
};

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 发送心跳指示
 *
 * 只有对端已订阅指示且记录过连接句柄时才真正发送，否则直接返回。
 */
void send_heart_rate_indication(void) {
    if (heart_rate_ind_status && heart_rate_chr_conn_handle_inited) {
        ble_gatts_indicate(heart_rate_chr_conn_handle,
                           heart_rate_chr_val_handle);
        ESP_LOGI(TAG, "heart rate indication sent!");
    }
}

/**
 * @brief GATT 属性注册回调
 *
 * 协议栈在建立属性表时逐个属性回调本函数，这里只打印日志。
 *
 * @param ctxt 注册上下文，含属性类型与句柄
 * @param arg  注册时透传的参数，本实现未使用
 */
void gatt_svr_register_cb(struct ble_gatt_register_ctxt *ctxt, void *arg) {
    /* Local variables */
    char buf[BLE_UUID_STR_LEN];

    /* Handle GATT attributes register events */
    switch (ctxt->op) {

    /* Service register event */
    case BLE_GATT_REGISTER_OP_SVC:
        ESP_LOGD(TAG, "registered service %s with handle=%d",
                 ble_uuid_to_str(ctxt->svc.svc_def->uuid, buf),
                 ctxt->svc.handle);
        break;

    /* Characteristic register event */
    case BLE_GATT_REGISTER_OP_CHR:
        ESP_LOGD(TAG,
                 "registering characteristic %s with "
                 "def_handle=%d val_handle=%d",
                 ble_uuid_to_str(ctxt->chr.chr_def->uuid, buf),
                 ctxt->chr.def_handle, ctxt->chr.val_handle);
        break;

    /* Descriptor register event */
    case BLE_GATT_REGISTER_OP_DSC:
        ESP_LOGD(TAG, "registering descriptor %s with handle=%d",
                 ble_uuid_to_str(ctxt->dsc.dsc_def->uuid, buf),
                 ctxt->dsc.handle);
        break;

    /* Unknown event */
    default:
        assert(0);
        break;
    }
}

/**
 * @brief 订阅事件回调，更新心跳特征的连接与订阅状态
 *
 * @param event 由 GAP 事件回调转来的订阅事件
 */
void gatt_svr_subscribe_cb(struct ble_gap_event *event) 
{
    /* Check connection handle */
    if (event->subscribe.conn_handle != BLE_HS_CONN_HANDLE_NONE) 
    {
        ESP_LOGI(TAG, "subscribe event; conn_handle=%d attr_handle=%d",
                 event->subscribe.conn_handle, event->subscribe.attr_handle);
    } 
    else 
    {
        ESP_LOGI(TAG, "subscribe by nimble stack; attr_handle=%d",
                 event->subscribe.attr_handle);
    }

    /* Check attribute handle */
    if (event->subscribe.attr_handle == heart_rate_chr_val_handle) {
        /* Update heart rate subscription status */
        heart_rate_chr_conn_handle = event->subscribe.conn_handle;
        heart_rate_chr_conn_handle_inited = true;
        heart_rate_ind_status = event->subscribe.cur_indicate;
    }
}

/**
 * @brief 初始化 GATT 服务并把服务表注册进协议栈
 *
 * 顺序是固定的：先初始化通用属性服务，再统计数量，最后添加服务表。
 *
 * @return 0 成功, 其它值为 NimBLE 返回的错误码
 */
int gatt_svc_init(void) 
{
    /* Local variables */
    int rc = 0;

    /* 1. GATT service initialization */
    ble_svc_gatt_init();

    /* 2. Update GATT services counter */
    rc = ble_gatts_count_cfg(gatt_svr_svcs);
    if (rc != 0) 
    {
        return rc;
    }

    /* 3. Add GATT services */
    rc = ble_gatts_add_svcs(gatt_svr_svcs);
    if (rc != 0) 
    {
        return rc;
    }

    return 0;
}

/**
 * @brief 挂上协议栈 GATT 侧的注册回调
 *
 * 属性注册时协议栈会逐项调用 gatt_svr_register_cb，这里只用来打印日志。
 * 必须在宿主任务启动前调用，属性表在 host 启动时才真正建立。
 */
void gatt_stack_config_init(void) 
{
    ble_hs_cfg.gatts_register_cb = gatt_svr_register_cb;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/* ==========================================================================
 * 心跳服务 0x180D 的访问回调
 * ========================================================================== */

/**
 * @brief 心跳特征的读写回调
 *
 * 只处理读：把当前心率写进第 2 字节后返回 2 字节数据。
 *
 * @param conn_handle 发起访问的连接句柄
 * @param attr_handle 被访问的特征 value handle
 * @param ctxt        访问上下文，含操作类型与数据 mbuf
 * @param arg         注册特征时透传的参数，本实现未使用
 * @return 0 成功, 否则为 ATT 错误码
 */
static int heart_rate_chr_access(uint16_t conn_handle, uint16_t attr_handle,
                                 struct ble_gatt_access_ctxt *ctxt, void *arg) {
    /* Local variables */
    int rc = 0;

    /* Handle access events */
    /* Note: Heart rate characteristic is read only */
    switch (ctxt->op) {

    /* Read characteristic event */
    case BLE_GATT_ACCESS_OP_READ_CHR:
        /* Verify connection handle */
        if (conn_handle != BLE_HS_CONN_HANDLE_NONE) {
            ESP_LOGI(TAG, "characteristic read; conn_handle=%d attr_handle=%d",
                     conn_handle, attr_handle);
        } else {
            ESP_LOGI(TAG, "characteristic read by nimble stack; attr_handle=%d",
                     attr_handle);
        }

        /* Verify attribute handle */
        if (attr_handle == heart_rate_chr_val_handle) {
            /* Update access buffer value */
            heart_rate_chr_val[1] = get_heart_rate();
            rc = os_mbuf_append(ctxt->om, &heart_rate_chr_val,
                                sizeof(heart_rate_chr_val));
            return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
        }
        goto error;

    /* Unknown event */
    default:
        goto error;
    }

error:
    ESP_LOGE(
        TAG,
        "unexpected access operation to heart rate characteristic, opcode: %d",
        ctxt->op);
    return BLE_ATT_ERR_UNLIKELY;
}

/* ==========================================================================
 * 自动化 IO 服务 0x1815 的访问回调
 * ========================================================================== */

/**
 * @brief LED 特征的写回调
 *
 * 只处理写，且要求写入长度恰好 1 字节：非 0 开灯，0 关灯。
 *
 * @param conn_handle 发起访问的连接句柄
 * @param attr_handle 被访问的特征 value handle
 * @param ctxt        访问上下文，含操作类型与数据 mbuf
 * @param arg         注册特征时透传的参数，本实现未使用
 * @return 0 成功, 否则为 ATT 错误码
 */
static int led_chr_access(uint16_t conn_handle, uint16_t attr_handle,
                          struct ble_gatt_access_ctxt *ctxt, void *arg) {
    /* Local variables */
    int rc = 0;

    /* Handle access events */
    /* Note: LED characteristic is write only */
    switch (ctxt->op) {

    /* Write characteristic event */
    case BLE_GATT_ACCESS_OP_WRITE_CHR:
        /* Verify connection handle */
        if (conn_handle != BLE_HS_CONN_HANDLE_NONE) {
            ESP_LOGI(TAG, "characteristic write; conn_handle=%d attr_handle=%d",
                     conn_handle, attr_handle);
        } else {
            ESP_LOGI(TAG,
                     "characteristic write by nimble stack; attr_handle=%d",
                     attr_handle);
        }

        /* Verify attribute handle */
        if (attr_handle == led_chr_val_handle) {
            /* Verify access buffer length */
            if (ctxt->om->om_len == 1) {
                /* Turn the LED on or off according to the operation bit */
                if (ctxt->om->om_data[0]) {
                    led_on();
                    ESP_LOGI(TAG, "led turned on!");
                } else {
                    led_off();
                    ESP_LOGI(TAG, "led turned off!");
                }
            } else {
                goto error;
            }
            return rc;
        }
        goto error;

    /* Unknown event */
    default:
        goto error;
    }

error:
    ESP_LOGE(TAG,
             "unexpected access operation to led characteristic, opcode: %d",
             ctxt->op);
    return BLE_ATT_ERR_UNLIKELY;
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
