/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "ble_log.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>

#include "esp_log.h"

#include "os/os_mutex.h"

#include "host/ble_att.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "os/os_mbuf.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/
#define TAG "BLE_LOG"

/* ATT 头部开销，分片时从 MTU 中扣除 */
#define BLE_LOG_ATT_HEADER_LEN  3

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/
static int  ble_log_chr_access(uint16_t conn_handle, uint16_t attr_handle,
                               struct ble_gatt_access_ctxt *ctxt, void *arg);
static bool ble_log_ready(void);
static void ble_log_send(const char *data, uint16_t len);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

static bool             g_initialized;
static ble_log_level_t  g_level = BLE_LOG_DEFAULT_LEVEL;

/* 日志特征句柄，协议栈注册后回写；为 0 说明还没注册完成 */
static uint16_t g_log_val_handle;

/* 连接与订阅状态，由 ble_log_on_connect() / ble_log_on_subscribe() 更新 */
static uint16_t g_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static bool     g_notify_enabled;

/* 一行日志的分片必须连续，否则多任务同时写会把分片交错 */
static os_mutex_t g_send_mutex;

static const char g_level_chars[] = {' ', 'E', 'W', 'I', 'D', 'V'};

/* 日志服务与特征 UUID，字节按低字节在前填写，与旧模块保持一致。
   手机端（nRF Connect）显示为：
     服务 404f4e4d-4c4b-4a49-4847-464544434241
     特征 505f5e5d-5c5b-5a59-5857-565554535251 */
static const ble_uuid128_t g_log_svc_uuid =
    BLE_UUID128_INIT(0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48,
                     0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F, 0x40);
static const ble_uuid128_t g_log_chr_uuid =
    BLE_UUID128_INIT(0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58,
                     0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F, 0x50);

/* 日志服务：一个只通知的特征。access_cb 不能留 NULL，
   NimBLE 的 ble_gatts_chr_is_sane() 会判为非法，所以给一个只拒绝读写的空实现。 */
static const struct ble_gatt_svc_def g_log_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &g_log_svc_uuid.u,
        .characteristics =
            (struct ble_gatt_chr_def[]){
                {
                    .uuid       = &g_log_chr_uuid.u,
                    .access_cb  = ble_log_chr_access,
                    .flags      = BLE_GATT_CHR_F_NOTIFY,
                    .val_handle = &g_log_val_handle,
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
 * @brief 初始化日志通道：注册日志服务并创建发送互斥量
 *
 * @param config 日志配置，不能为空
 * @return 0 成功, -1 参数错误, -2 服务注册失败
 */
int ble_log_init(void)
{
    int rc;

    /* 宏是编译期常量，这里只做一次范围检查，写错时早失败 */
    if (BLE_LOG_DEFAULT_LEVEL > BLE_LOG_LEVEL_VERBOSE)
    {
        ESP_LOGE(TAG, "invalid BLE_LOG_DEFAULT_LEVEL");
        return -1;
    }

    if (g_initialized)
    {
        return 0;
    }

    if (g_send_mutex.handle == NULL)
    {
        ef_err_t mutex_ret = os_mutex_create(&g_send_mutex);
        /* 发送互斥量创建失败会影响 BLE 日志分片，初始化直接失败。 */
        if (mutex_ret != EF_OK)
        {
            ESP_LOGE(TAG, "create send mutex failed");
            return -2;
        }
    }

    /* count 累加资源、add 追加服务表，两者都允许在宿主任务启动前调用 */
    rc = ble_gatts_count_cfg(g_log_svcs);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "gatt count cfg failed: %d", rc);
        return -2;
    }

    rc = ble_gatts_add_svcs(g_log_svcs);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "gatt add svcs failed: %d", rc);
        return -2;
    }

    g_level = BLE_LOG_DEFAULT_LEVEL;
    g_initialized = true;
    return 0;
}

/**
 * @brief 停止写日志
 *
 * @return 0 始终成功
 */
int ble_log_deinit(void)
{
    g_initialized = false;
    return 0;
}

/**
 * @brief 设置运行期过滤级别
 *
 * @param level 目标级别，超出范围的值被忽略
 */
void ble_log_set_level(ble_log_level_t level)
{
    if (level > BLE_LOG_LEVEL_VERBOSE)
    {
        return;
    }

    g_level = level;
}

/**
 * @brief 格式化一行日志并通过 BLE 通知特征发出
 *
 * @param level  日志级别
 * @param tag    日志标签，NULL 按空串处理
 * @param format printf 风格格式串，NULL 时直接返回
 */
void ble_log_write(ble_log_level_t level, const char *tag, const char *format, ...)
{
    char    line[BLE_LOG_LINE_MAX];
    size_t  line_size = sizeof(line);
    int     offset;
    int     written;
    va_list args;

    if (!g_initialized || !format)
    {
        return;
    }

    if (level == BLE_LOG_LEVEL_NONE || level > g_level)
    {
        return;
    }

    /* 未连接或对端未订阅时直接丢弃，不付出格式化开销 */
    if (!ble_log_ready())
    {
        return;
    }

    if (!tag)
    {
        tag = "";
    }

#if BLE_LOG_USE_TIME
    offset = snprintf(line, line_size, "%c (%lu) %s: ",
                      g_level_chars[level],
                      (unsigned long)BLE_LOG_GET_TIME_MS(), tag);
#else
    offset = snprintf(line, line_size, "%c %s: ", g_level_chars[level], tag);
#endif

    if (offset < 0)
    {
        return;
    }

    if ((size_t)offset >= line_size - 1)
    {
        /* 头部已经占满，正文无法追加 */
        offset           = (int)line_size - 1;
        line[offset - 1] = '\n';
        ble_log_send(line, (uint16_t)offset);
        return;
    }

    va_start(args, format);
    written = vsnprintf(line + offset, line_size - offset, format, args);
    va_end(args);

    if (written < 0)
    {
        return;
    }

    if ((size_t)written < line_size - offset)
    {
        offset += written;
    }
    else
    {
        /* 正文被截断，末字节留给 '\n' */
        offset = (int)line_size - 1;
    }

    line[offset] = '\n';
    offset++;

    ble_log_send(line, (uint16_t)offset);
}

/**
 * @brief 连接状态变化时由 GAP 事件回调转发
 *
 * @param conn_handle 连接句柄
 * @param connected   true 表示刚建立连接，false 表示已断开
 */
void ble_log_on_connect(uint16_t conn_handle, bool connected)
{
    if (connected)
    {
        g_conn_handle = conn_handle;
        return;
    }

    /* 订阅状态属于单条连接，断开后作废 */
    g_conn_handle    = BLE_HS_CONN_HANDLE_NONE;
    g_notify_enabled = false;
}

/**
 * @brief CCCD 订阅变化时由 GATT 订阅回调转发
 *
 * @param attr_handle    发生变化的特征 value handle
 * @param notify_enabled 对端是否已打开通知
 */
void ble_log_on_subscribe(uint16_t attr_handle, bool notify_enabled)
{
    if (attr_handle != g_log_val_handle)
    {
        return;
    }

    g_notify_enabled = notify_enabled;

    /* 刚打开通知时先发一条，手机端连上后马上能看到输出 */
    if (notify_enabled)
    {
        ble_log_write(BLE_LOG_LEVEL_INFO, "BLE_LOG", "log service subscribed");
    }
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief 日志特征的访问回调
 *
 * 该特征只有 NOTIFY，读和写都应被拒绝，这里的实现只为满足
 * NimBLE 对 access_cb 非空的要求。
 *
 * @param conn_handle 连接句柄
 * @param attr_handle 特征 value handle
 * @param ctxt        访问上下文
 * @param arg         未使用
 * @return ATT 错误码
 */
static int ble_log_chr_access(uint16_t conn_handle, uint16_t attr_handle,
                              struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;

    switch (ctxt->op)
    {
    case BLE_GATT_ACCESS_OP_READ_CHR:
        return BLE_ATT_ERR_READ_NOT_PERMITTED;

    case BLE_GATT_ACCESS_OP_WRITE_CHR:
        return BLE_ATT_ERR_WRITE_NOT_PERMITTED;

    default:
        return BLE_ATT_ERR_UNLIKELY;
    }
}

/**
 * @brief 判断此刻能否发日志
 *
 * @return true 表示已初始化、已连接、已注册句柄且对端已订阅
 */
static bool ble_log_ready(void)
{
    if (!g_initialized || !g_notify_enabled)
    {
        return false;
    }

    if (g_conn_handle == BLE_HS_CONN_HANDLE_NONE || g_log_val_handle == 0)
    {
        return false;
    }

    return true;
}

/**
 * @brief 按 MTU 分片发送一行日志
 *
 * 互斥量包住整个分片循环而不是单次发送：一旦两个任务的分片交替，
 * 手机端收到的就是一串无法还原的字节流。
 *
 * @param data 待发送数据
 * @param len  数据长度
 */
static void ble_log_send(const char *data, uint16_t len)
{
    struct os_mbuf *om;
    uint16_t        chunk_max;
    uint16_t        chunk_len;
    uint16_t        offset = 0;

    if (!data || len == 0)
    {
        return;
    }

    chunk_max = ble_att_mtu(g_conn_handle);
    if (chunk_max <= BLE_LOG_ATT_HEADER_LEN)
    {
        return;
    }
    chunk_max -= BLE_LOG_ATT_HEADER_LEN;

    if (g_send_mutex.handle == NULL)
    {
        return;
    }

    if (os_mutex_lock(&g_send_mutex, OS_WAIT_FOREVER) != EF_OK)
    {
        return;
    }

    while (offset < len)
    {
        chunk_len = (len - offset) > chunk_max ? chunk_max : (len - offset);

        om = ble_hs_mbuf_from_flat(data + offset, chunk_len);
        if (!om)
        {
            break;
        }

        if (ble_gatts_notify_custom(g_conn_handle, g_log_val_handle, om) != 0)
        {
            break;
        }

        offset += chunk_len;
    }

    (void)os_mutex_unlock(&g_send_mutex);
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
