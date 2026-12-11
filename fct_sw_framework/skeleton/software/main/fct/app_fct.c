/****************************************************************************/
/*								Includes									*/
/****************************************************************************/
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "rtos/app_rtos.h"

#include "drv_fct.h"
#include "app_fct.h"

/****************************************************************************/
/*								Macros										*/
/****************************************************************************/

/* 协议版本号，当前固定为 1 */
#define APP_FCT_PROTOCOL_VERSION    1U

/* 协议单行上限（含 CRLF） */
#define APP_FCT_LINE_MAX            1024U

/* toolNum 最大字符数，协议 §2.1 */
#define APP_FCT_TOOL_NUM_MAX        64U

/* 帧头、固定字段等长度预留，用于校验发送缓冲是否够用 */
#define APP_FCT_FRAME_RESERVE       160U

/* rage 上限，协议规定超过 65535 按 65535 处理 */
#define APP_FCT_RAGE_MAX            65535U

/* 本工装单工位，上报帧的 station 字段固定为 1，协议 §2.2 */
#define APP_FCT_STATION             1U

/* 1 秒对应的帧数，按发送间隔向上取整 */
#define APP_FCT_FRAMES_PER_SECOND   ((1000U + (APP_FCT_SNAP_PERIOD_MS) - 1U) / \
                                 (APP_FCT_SNAP_PERIOD_MS))

/* 终值最短可见帧数：协议要求至少 3 帧或 1 秒，取较长者 */
#define APP_FCT_RESULT_MIN_FRAMES   ((APP_FCT_FRAMES_PER_SECOND > 3U) ? \
                                 APP_FCT_FRAMES_PER_SECOND : 3U)

/* 达到 rage 上限所需的帧数，先按帧数封顶再换算，避免乘法溢出 */
#define APP_FCT_RAGE_FRAMES_MAX     (((uint32_t)APP_FCT_RAGE_MAX * 1000U) / \
                                 (uint32_t)APP_FCT_SNAP_PERIOD_MS)

#if ((APP_FCT_SN_MAX) < 1U) || ((APP_FCT_SN_MAX) > 64U)
#error "APP_FCT_SN_MAX must be in range 1..64"
#endif

#if ((APP_FCT_LOG_TEXT_MAX) < 1U) || ((APP_FCT_LOG_TEXT_MAX) > 256U)
#error "APP_FCT_LOG_TEXT_MAX must be in range 1..256"
#endif

#if ((APP_FCT_EXT_MAX) < 1U) || ((APP_FCT_EXT_MAX) > 4U)
#error "APP_FCT_EXT_MAX must be in range 1..4"
#endif

#if ((APP_FCT_EXT_KEY_MAX) < 1U) || ((APP_FCT_EXT_KEY_MAX) > 16U)
#error "APP_FCT_EXT_KEY_MAX must be in range 1..16"
#endif

#if ((APP_FCT_EXT_VALUE_MAX) < 1U) || ((APP_FCT_EXT_VALUE_MAX) > 32U)
#error "APP_FCT_EXT_VALUE_MAX must be in range 1..32"
#endif

#if ((APP_FCT_SNAP_PERIOD_MS) < 200U) || ((APP_FCT_SNAP_PERIOD_MS) > 1000U)
#error "APP_FCT_SNAP_PERIOD_MS must be in range 200..1000"
#endif

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief  上报状态，对应协议 state 字段
 */
typedef enum
{
    APP_FCT_STATE_IDLE = 0, /* 空闲，可开始新一轮 */
    APP_FCT_STATE_TESTING,  /* 测试进行中，允许发 LOG */
} app_fct_state_t;

/**
 * @brief  一个扩展字段槽位
 */
typedef struct
{
    char key[APP_FCT_EXT_KEY_MAX + 1];     /* 已校验的键名 */
    char value[APP_FCT_EXT_VALUE_MAX + 1]; /* 值原文 */
    bool used;                             /* 槽位是否占用 */
} app_fct_ext_item_t;

/**
 * @brief  单工位的上报状态
 */
typedef struct
{
    app_fct_state_t    state;              /* 快照 state 字段 */
    char               sn[APP_FCT_SN_MAX + 1]; /* SN 原文，空串表示 sn=- */
    app_fct_result_t   res;                /* 最近一次终值 */
    uint16_t           code;               /* 终值错误码，res=NONE 时无意义 */
    uint32_t           rid;                /* 最近一次终值的序号，重启归零 */
    uint32_t           result_frames;      /* 终值产生后已成功上报的帧数，兼作 rage */
    app_fct_ext_item_t ext[APP_FCT_EXT_MAX]; /* 展示用扩展字段 */
} app_fct_station_t;

/****************************************************************************/
/*						Prototypes Of Local Functions						*/
/****************************************************************************/

static bool         app_fct_id_char_valid(char ch);
static bool         app_fct_tool_num_valid(const char *tool_num);
static bool         app_fct_sn_valid(const char *sn);
static bool         app_fct_ext_key_valid(const char *key);
static bool         app_fct_ext_value_valid(const char *value);
static void         app_fct_clean_text(char *dst, uint32_t dst_size, const char *src);
static const char  *app_fct_result_name(app_fct_result_t result);
static bool         app_fct_terminal_ready(const app_fct_station_t *st);
static void         app_fct_clear_terminal(app_fct_station_t *st);
static uint16_t     app_fct_rage_seconds(const app_fct_station_t *st);
static int          app_fct_send_buffer(int len);
static int          app_fct_send_snap(void);
static int          app_fct_send_log(app_fct_log_level_t level, const char *text);

/* 以下内部实现都要求调用方已持有 app_rtos_fct_lock() */
static int32_t app_fct_init_locked(void);
static int32_t app_fct_deinit_locked(void);
static int32_t app_fct_poll_locked(void);
static int32_t app_fct_set_sn_locked(const char *sn);
static int32_t app_fct_start_locked(void);
static int32_t app_fct_log_locked(app_fct_log_level_t level, const char *text);
static int32_t app_fct_result_locked(app_fct_result_t result, uint16_t error_code);
static int32_t app_fct_end_locked(void);
static int32_t app_fct_set_ext_locked(const char *key, const char *value);
static int32_t app_fct_clear_ext_locked(void);

/****************************************************************************/
/*							Global Variables								*/
/****************************************************************************/

static bool                 g_initialized;                  /* 模块是否已初始化 */
static app_fct_station_t    g_station;                      /* 单工位上报状态 */
static uint8_t              g_tx_buf[APP_FCT_TX_BUF_SIZE];  /* 单帧组帧缓冲 */

/* LOG 级别到协议单字母缩写的映射，下标为 app_fct_log_level_t */
static const char g_log_level_char[] =
{
    'I',
    'W',
    'E',
    'D',
};

/****************************************************************************/
/*							Exported Functions    						    */
/****************************************************************************/

/**
 * @brief 上报任务入口，供 app_rtos 创建任务。
 *
 * @param p_arg 未使用，固定传 NULL
 */
void app_fct_task(void *p_arg)
{
    (void)p_arg;

    for (;;)
    {
        app_fct_poll();
        vTaskDelay(pdMS_TO_TICKS(APP_FCT_SNAP_PERIOD_MS));
    }
}

/**
 * @brief 初始化 FCT 上报。
 *
 * @return 0 成功；-1 编译期配置非法；-3 串口初始化失败；-4 首帧发送失败
 */
int32_t app_fct_init(void)
{
    int32_t ret;

    app_rtos_fct_lock();
    ret = app_fct_init_locked();
    app_rtos_fct_unlock();

    return ret;
}

/**
 * @brief 反初始化 FCT 上报。
 *
 * @return 0 成功
 */
int32_t app_fct_deinit(void)
{
    int32_t ret;

    app_rtos_fct_lock();
    ret = app_fct_deinit_locked();
    app_rtos_fct_unlock();

    return ret;
}

/**
 * @brief 发送一帧工位快照。
 */
void app_fct_poll(void)
{
    app_rtos_fct_lock();
    (void)app_fct_poll_locked();
    app_rtos_fct_unlock();
}

/**
 * @brief 开始一轮测试。
 *
 * @return 0 成功；-1 未初始化；-3 不在 IDLE，或终值可见窗口未满足
 */
int32_t app_fct_start(void)
{
    int32_t ret;

    app_rtos_fct_lock();
    ret = app_fct_start_locked();
    if (ret == 0)
    {
        /* 立即补一帧 TESTING 快照，本轮 LOG 才能被上位机关联 */
        (void)app_fct_poll_locked();
    }
    app_rtos_fct_unlock();

    return ret;
}

/**
 * @brief 结束本轮测试。
 *
 * @return 0 成功；-1 未初始化；-3 不在 TESTING
 */
int32_t app_fct_end(void)
{
    int32_t ret;

    app_rtos_fct_lock();
    ret = app_fct_end_locked();
    app_rtos_fct_unlock();

    return ret;
}

/**
 * @brief 上报本轮终值 OK。
 *
 * @return 0 成功；-1 未初始化；-3 不在 TESTING 或本轮已产生终值
 */
int32_t app_fct_result_ok(void)
{
    int32_t ret;

    app_rtos_fct_lock();
    ret = app_fct_result_locked(APP_FCT_RESULT_OK, APP_FCT_ERROR_CODE_NONE);
    app_rtos_fct_unlock();

    return ret;
}

/**
 * @brief 上报本轮终值 NG。
 *
 * @param err_code 错误码，1~99 为工装/流程码
 * @return 0 成功；-1 未初始化；-2 错误码为 0；-3 不在 TESTING 或已产生终值
 */
int32_t app_fct_result_ng(uint16_t err_code)
{
    int32_t ret;

    /* 0 是 OK 的固定码，NG 必须给出非 0 码 */
    if (err_code == 0U)
    {
        return -2;
    }

    app_rtos_fct_lock();
    ret = app_fct_result_locked(APP_FCT_RESULT_NG, err_code);
    app_rtos_fct_unlock();

    return ret;
}

/**
 * @brief 发送一条过程 LOG。
 *
 * @param level 日志级别
 * @param p_text 日志内容
 * @return 0 成功；-1 未初始化；-2 参数非法；-3 不在 TESTING 或已判定；-4 发送失败
 */
int32_t app_fct_log(app_fct_log_level_t level, const char *p_text)
{
    int32_t ret;

    app_rtos_fct_lock();
    ret = app_fct_log_locked(level, p_text);
    app_rtos_fct_unlock();

    return ret;
}

/**
 * @brief 按 printf 格式发送一条过程 LOG。
 *
 * @param level 日志级别
 * @param p_fmt 格式字符串，不能为 NULL
 * @param ... 格式参数
 * @return 0 成功，其余同 app_fct_log()
 */
int32_t app_fct_logf(app_fct_log_level_t level, const char *p_fmt, ...)
{
    char text[APP_FCT_LOG_TEXT_MAX + 1];
    va_list args;

    if (p_fmt == NULL)
    {
        return -2;
    }

    /* 只在本地格式化，不持锁；发送转 app_fct_log() 统一加锁 */
    va_start(args, p_fmt);
    (void)vsnprintf(text, sizeof(text), p_fmt, args);
    va_end(args);

    return app_fct_log(level, text);
}

/**
 * @brief 设置被测设备 SN。
 *
 * @param sn SN 原文；NULL、空串或 "-" 表示不提供 SN
 * @return 0 成功；-1 未初始化；-2 参数非法；-3 状态不允许
 */
int32_t app_fct_set_sn(const char *sn)
{
    int32_t ret;

    app_rtos_fct_lock();
    ret = app_fct_set_sn_locked(sn);
    app_rtos_fct_unlock();

    return ret;
}

/**
 * @brief 设置或移除一个扩展字段。
 *
 * @param key 键名；value 为 NULL 表示移除
 * @return 0 成功；-1 未初始化；-2 参数非法
 */
int32_t app_fct_set_ext(const char *key, const char *value)
{
    int32_t ret;

    app_rtos_fct_lock();
    ret = app_fct_set_ext_locked(key, value);
    app_rtos_fct_unlock();

    return ret;
}

/**
 * @brief 清空全部扩展字段。
 *
 * @return 0 成功；-1 未初始化
 */
int32_t app_fct_clear_ext(void)
{
    int32_t ret;

    app_rtos_fct_lock();
    ret = app_fct_clear_ext_locked();
    app_rtos_fct_unlock();

    return ret;
}

/**
 * @brief  初始化 FCT 模块
 *
 * @return 0: 成功, -1: 配置无效, -3: 串口初始化失败,
 *         -4: 首帧快照发送失败（已回滚初始化）
 * @note   初始化结束前会立即发一帧 res=NONE 快照，满足协议
 *         “初始化完成后立即开始周期发送”的要求，调用方随后可以立刻开始
 *         测试或产生终值。
 *         模块为单实例，重复调用会先反初始化。
 */
static int32_t app_fct_init_locked(void)
{
    /* 工装编号是编译期常量，非法配置直接拒绝启动 */
    if (!app_fct_tool_num_valid(APP_FCT_TOOL_NUM))
    {
        return -1;
    }

    /* 缓冲至少要容纳最长 LOG，以及带最长 SN 和全部扩展字段的 SNAP；
     * 同时不能超过协议单行上限 */
    if ((uint32_t)APP_FCT_TX_BUF_SIZE <= (uint32_t)APP_FCT_LOG_TEXT_MAX + APP_FCT_FRAME_RESERVE ||
        (uint32_t)APP_FCT_TX_BUF_SIZE <= (uint32_t)APP_FCT_SN_MAX +
            (uint32_t)APP_FCT_EXT_MAX * ((uint32_t)APP_FCT_EXT_KEY_MAX +
                                     (uint32_t)APP_FCT_EXT_VALUE_MAX + 2U) +
            APP_FCT_FRAME_RESERVE ||
        (uint32_t)APP_FCT_TX_BUF_SIZE > (uint32_t)APP_FCT_LINE_MAX)
    {
        return -1;
    }

    /* 已在运行则先释放旧实例 */
    if (g_initialized)
    {
        app_fct_deinit_locked();
    }

    /* 硬件初始化失败时不保留半成品状态 */
    if (drv_fct_init() != 0)
    {
        return -3;
    }

    /* 上电初始状态：state=IDLE、res=NONE、rid=0 */
    memset(&g_station, 0, sizeof(g_station));

    g_initialized = true;

    /* 初始化完成即发出首帧快照，符合协议“初始化完成后立即开始周期发送”。
     * 首帧发不出去说明串口不可用，回滚初始化交回调用方处理 */
    if (app_fct_send_snap() != 0)
    {
        app_fct_deinit_locked();
        return -4;
    }

    return 0;
}

/**
 * @brief  反初始化 FCT 模块
 *
 * @return 0: 成功
 */
static int32_t app_fct_deinit_locked(void)
{
    /* 未初始化时直接返回 */
    if (!g_initialized)
    {
        return 0;
    }

    (void)drv_fct_deinit();

    /* 清掉上报状态，避免残留 SN / 终值 */
    memset(&g_station, 0, sizeof(g_station));
    g_initialized = false;

    return 0;
}

/**
 * @brief  发送一轮快照
 *
 * @return 0: 成功, -1: 模块未初始化, -4: 发送失败（下次调用重试）
 * @note   每次调用发一帧，发送节奏完全由调用方的任务/循环周期决定，
 *         模块内部不计时；状态变化只在下一帧快照中体现，不额外插帧。
 */
static int32_t app_fct_poll_locked(void)
{
    if (!g_initialized)
    {
        return -1;
    }

    return app_fct_send_snap();
}

/**
 * @brief  设置当前被测设备的 SN
 *
 * @param  sn      SN 原文；NULL、空串或 "-" 表示不提供 SN
 * @return 0: 成功, -1: 未初始化, -2: 参数错误,
 *         -3: 处于 TESTING，或终值可见窗口未满足
 */
static int32_t app_fct_set_sn_locked(const char *sn)
{
    const char *src;

    if (!g_initialized)
    {
        return -1;
    }

    /* "-" 是协议里的“无”，不保存为字面 SN */
    src = (sn == NULL) ? "" : sn;
    if (strcmp(src, "-") == 0)
    {
        src = "";
    }

    /* SN 只允许协议字符集，且不能超过最大长度；不做转义 */
    if (!app_fct_sn_valid(src))
    {
        return -2;
    }

    /* SN 未变化时无需更新，也不触碰终值 */
    if (strcmp(g_station.sn, src) == 0)
    {
        return 0;
    }

    /* 协议禁止在 state=TESTING 期间改变 SN，换板需先结束本轮 */
    if (g_station.state == APP_FCT_STATE_TESTING)
    {
        return -3;
    }

    /* SN 变化会清空终值，必须等终值满足最短可见窗口 */
    if (!app_fct_terminal_ready(&g_station))
    {
        return -3;
    }

    /* SN 变化即按协议清空终值（rid 不变），下一帧快照即可体现 */
    app_fct_clear_terminal(&g_station);
    memcpy(g_station.sn, src, strlen(src) + 1U);

    return 0;
}

/**
 * @brief  开始一轮测试：IDLE -> TESTING
 *
 * @return 0: 成功, -1: 未初始化, -3: 状态或可见窗口不允许
 */
static int32_t app_fct_start_locked(void)
{
    if (!g_initialized)
    {
        return -1;
    }

    /* 只有 IDLE 才能开始新的一轮 */
    if (g_station.state != APP_FCT_STATE_IDLE)
    {
        return -3;
    }

    /* 上一轮终值必须先满足可见窗口，避免上位机漏记 */
    if (!app_fct_terminal_ready(&g_station))
    {
        return -3;
    }

    /* 进入新的一轮时清掉上一轮终值，rid 保持不变 */
    app_fct_clear_terminal(&g_station);
    g_station.state = APP_FCT_STATE_TESTING;

    return 0;
}

/**
 * @brief  发送一条过程 LOG
 *
 * @param  level   日志级别
 * @param  text    日志内容
 * @return 0: 成功, -1: 未初始化, -2: 参数错误, -3: 状态不允许, -4: 发送失败
 */
static int32_t app_fct_log_locked(app_fct_log_level_t level, const char *text)
{
    if (!g_initialized)
    {
        return -1;
    }

    if (text == NULL || level < APP_FCT_LOG_LEVEL_INFO || level > APP_FCT_LOG_LEVEL_DEBUG)
    {
        return -2;
    }

    /* LOG 只应出现在 TESTING 且本轮尚未判定期间 */
    if (g_station.state != APP_FCT_STATE_TESTING || g_station.res != APP_FCT_RESULT_NONE)
    {
        return -3;
    }

    return app_fct_send_log(level, text);
}

/**
 * @brief  产生本轮终值
 *
 * @param  result     APP_FCT_RESULT_OK 或 APP_FCT_RESULT_NG
 * @param  error_code 错误码，OK 固定 0，NG 必须非 0
 * @return 0: 成功, -1: 未初始化, -2: 参数错误, -3: 状态不允许
 */
static int32_t app_fct_result_locked(app_fct_result_t result, uint16_t error_code)
{
    if (!g_initialized)
    {
        return -1;
    }

    /* 只有 OK / NG 算终值，NONE 不能主动上报 */
    if (result != APP_FCT_RESULT_OK && result != APP_FCT_RESULT_NG)
    {
        return -2;
    }

    /* 协议要求 OK 对应 0、NG 对应非 0，矛盾组合直接拒绝 */
    if ((result == APP_FCT_RESULT_OK) != (error_code == APP_FCT_ERROR_CODE_NONE))
    {
        return -2;
    }

    /* 一轮只判定一次：TESTING 期间 res 已有值即本轮已判定 */
    if (g_station.state != APP_FCT_STATE_TESTING || g_station.res != APP_FCT_RESULT_NONE)
    {
        return -3;
    }

    /* 记录终值并开始累计可见窗口：rid 加一，帧数清零，
     * 从下一帧快照开始重复上报；帧数同时用于折算 rage */
    g_station.res           = result;
    g_station.code          = error_code;
    g_station.rid++;              /* rid 只在重启和产生终值时变化 */
    g_station.result_frames = 0;

    return 0;
}

/**
 * @brief  结束本轮测试：TESTING -> IDLE
 *
 * @return 0: 成功, -1: 未初始化, -3: 状态不允许
 * @note   未产生终值时 res 保持 NONE；已有终值则继续保留上报。
 */
static int32_t app_fct_end_locked(void)
{
    if (!g_initialized)
    {
        return -1;
    }

    /* 只有进行中的轮次才能结束 */
    if (g_station.state != APP_FCT_STATE_TESTING)
    {
        return -3;
    }

    /* 终值继续保留上报，这里只回落状态；
     * 结束后 res 仍是 OK/NG，但 state=IDLE 已能区分“本轮已结束” */
    g_station.state = APP_FCT_STATE_IDLE;

    return 0;
}

/**
 * @brief  设置或移除一个扩展字段
 *
 * @param  key     键名
 * @param  value   值原文；NULL 表示移除；1~APP_FCT_EXT_VALUE_MAX 个可打印
 *                 ASCII 字符，不能含逗号
 * @return 0: 成功, -1: 未初始化, -2: 参数错误、键名/值非法或槽位已满
 */
static int32_t app_fct_set_ext_locked(const char *key, const char *value)
{
    uint32_t i;
    uint32_t free_slot = APP_FCT_EXT_MAX;

    if (!g_initialized)
    {
        return -1;
    }

    if (!app_fct_ext_key_valid(key))
    {
        return -2;
    }

    /* value 为 NULL 时删除同键槽位 */
    if (value == NULL)
    {
        for (i = 0; i < (uint32_t)APP_FCT_EXT_MAX; i++)
        {
            if (g_station.ext[i].used && strcmp(g_station.ext[i].key, key) == 0)
            {
                memset(&g_station.ext[i], 0, sizeof(g_station.ext[i]));
            }
        }

        return 0;
    }

    /* 值必须是 1~APP_FCT_EXT_VALUE_MAX 个可打印 ASCII，且不含逗号；
     * 协议不使用转义，非法值直接拒绝 */
    if (!app_fct_ext_value_valid(value))
    {
        return -2;
    }

    /* 遍历已有槽位：同键直接覆盖，同时记住第一个空槽 */
    for (i = 0; i < (uint32_t)APP_FCT_EXT_MAX; i++)
    {
        if (g_station.ext[i].used && strcmp(g_station.ext[i].key, key) == 0)
        {
            memcpy(g_station.ext[i].value, value, strlen(value) + 1U);
            return 0;
        }

        if (!g_station.ext[i].used && free_slot == (uint32_t)APP_FCT_EXT_MAX)
        {
            free_slot = i;
        }
    }

    /* 没有空槽可用 */
    if (free_slot == (uint32_t)APP_FCT_EXT_MAX)
    {
        return -2;
    }

    memcpy(g_station.ext[free_slot].key, key, strlen(key) + 1U);
    memcpy(g_station.ext[free_slot].value, value, strlen(value) + 1U);
    g_station.ext[free_slot].used = true;

    return 0;
}

/**
 * @brief  清空全部扩展字段
 *
 * @return 0: 成功, -1: 未初始化
 */
static int32_t app_fct_clear_ext_locked(void)
{
    if (!g_initialized)
    {
        return -1;
    }

    /* 一次性释放全部槽位 */
    memset(g_station.ext, 0, sizeof(g_station.ext));

    return 0;
}

/****************************************************************************/
/*							Static Functions    						    */
/****************************************************************************/

/**
 * @brief  判断字符是否属于 toolNum / SN 的允许字符集
 *
 * @param  ch 字符
 * @return true: 字母、数字、'-'、'_'、'.'
 */
static bool app_fct_id_char_valid(char ch)
{
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
           (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.';
}

/**
 * @brief  校验编译期配置的工装编号
 *
 * @param  tool_num 工装编号
 * @return true: 1~64 个协议允许字符，且不是单独的 "-"
 */
static bool app_fct_tool_num_valid(const char *tool_num)
{
    uint32_t i;

    if (tool_num == NULL || tool_num[0] == '\0' ||
        strcmp(tool_num, "-") == 0)
    {
        return false;
    }

    for (i = 0; tool_num[i] != '\0'; i++)
    {
        if (i >= (uint32_t)APP_FCT_TOOL_NUM_MAX || !app_fct_id_char_valid(tool_num[i]))
        {
            return false;
        }
    }

    return true;
}

/**
 * @brief  校验 SN
 *
 * @param  sn SN 原文，空串表示工装不提供 SN
 * @return true: 空串，或 1~APP_FCT_SN_MAX 个协议允许字符
 */
static bool app_fct_sn_valid(const char *sn)
{
    uint32_t i;

    if (sn == NULL || sn[0] == '\0')
    {
        return true;
    }

    for (i = 0; sn[i] != '\0'; i++)
    {
        if (i >= (uint32_t)APP_FCT_SN_MAX || !app_fct_id_char_valid(sn[i]))
        {
            return false;
        }
    }

    return true;
}

/**
 * @brief  把 LOG 文本清洗成协议允许的可打印 ASCII
 *
 * @param  dst      输出缓冲区
 * @param  dst_size 缓冲区字节数，含结尾 '\0'
 * @param  src      输入文本
 * @note   控制字符、CR/LF 和非 ASCII 字节逐个替换为 '?'，超长截断；
 *         半角逗号是 LOG 文本的合法字符，保留。
 */
static void app_fct_clean_text(char *dst, uint32_t dst_size, const char *src)
{
    uint32_t i;

    for (i = 0; (i + 1U) < dst_size && src[i] != '\0'; i++)
    {
        uint8_t ch = (uint8_t)src[i];

        /* 非法字节统一替换为 ?，避免断行或非法帧 */
        dst[i] = (ch < 0x20U || ch > 0x7EU) ? '?' : src[i];
    }

    dst[i] = '\0';
}

/**
 * @brief  校验扩展字段键名
 *
 * @param  key 键名
 * @return true: 合法
 * @note  只允许小写字母、数字、下划线，长度 1~APP_FCT_EXT_KEY_MAX，
 *         且不能与固定字段重名。
 */
static bool app_fct_ext_key_valid(const char *key)
{
    uint32_t i;

    /* 空键名非法 */
    if (key == NULL || key[0] == '\0')
    {
        return false;
    }

    for (i = 0; key[i] != '\0'; i++)
    {
        /* 键名超长 */
        if (i >= (uint32_t)APP_FCT_EXT_KEY_MAX)
        {
            return false;
        }

        /* 只允许小写字母、数字、下划线 */
        if (!((key[i] >= 'a' && key[i] <= 'z') ||
              (key[i] >= '0' && key[i] <= '9') ||
              key[i] == '_'))
        {
            return false;
        }
    }

    /* 固定字段名不能复用作扩展键 */
    return !(strcmp(key, "state") == 0 || strcmp(key, "sn") == 0 ||
             strcmp(key, "res") == 0 || strcmp(key, "code") == 0 ||
             strcmp(key, "rid") == 0 || strcmp(key, "rage") == 0);
}

/**
 * @brief  校验扩展字段值
 *
 * @param  value 值原文
 * @return true: 1~APP_FCT_EXT_VALUE_MAX 个可打印 ASCII，且不含逗号
 */
static bool app_fct_ext_value_valid(const char *value)
{
    uint32_t i;

    if (value == NULL || value[0] == '\0')
    {
        return false;
    }

    for (i = 0; value[i] != '\0'; i++)
    {
        uint8_t ch = (uint8_t)value[i];

        if (i >= (uint32_t)APP_FCT_EXT_VALUE_MAX || ch < 0x20U || ch > 0x7EU ||
            ch == ',')
        {
            return false;
        }
    }

    return true;
}

/**
 * @brief  结果枚举转协议文本
 *
 * @param  result 结果枚举
 * @return NONE / OK / NG
 */
static const char *app_fct_result_name(app_fct_result_t result)
{
    switch (result)
    {
    case APP_FCT_RESULT_OK:     /* 通过 */
        return "OK";

    case APP_FCT_RESULT_NG:     /* 不通过 */
        return "NG";

    case APP_FCT_RESULT_NONE:   /* 未判定 */
    default:
        return "NONE";
    }
}

/**
 * @brief  计算本帧要上报的终值年龄
 *
 * @param  st 上报状态
 * @return 秒数，0~65535；res=NONE 时为 0
 * @note   模块不计时，按“已上报帧数 × APP_FCT_SNAP_PERIOD_MS”换算成秒，
 *         调用方需按该间隔调用 app_fct_poll()。
 */
static uint16_t app_fct_rage_seconds(const app_fct_station_t *st)
{
    if (st->res == APP_FCT_RESULT_NONE)
    {
        return 0;
    }

    /* 先按帧数封顶，避免乘 APP_FCT_SNAP_PERIOD_MS 时溢出 */
    if (st->result_frames >= (uint32_t)APP_FCT_RAGE_FRAMES_MAX)
    {
        return (uint16_t)APP_FCT_RAGE_MAX;
    }

    return (uint16_t)((st->result_frames * (uint32_t)APP_FCT_SNAP_PERIOD_MS) /
                      1000U);
}

/**
 * @brief  判断终值是否已满足最短可见窗口
 *
 * @param  st 上报状态
 * @return true: 没有终值，或已上报满 APP_FCT_RESULT_MIN_FRAMES 帧
 */
static bool app_fct_terminal_ready(const app_fct_station_t *st)
{
    /* 没有终值就没有可见性要求 */
    if (st->res == APP_FCT_RESULT_NONE)
    {
        return true;
    }

    return st->result_frames >= (uint32_t)APP_FCT_RESULT_MIN_FRAMES;
}

/**
 * @brief  清空终值，保留 rid
 *
 * @param  st 上报状态
 */
static void app_fct_clear_terminal(app_fct_station_t *st)
{
    st->res           = APP_FCT_RESULT_NONE;
    st->code          = APP_FCT_ERROR_CODE_NONE;
    st->result_frames = 0;
}

/**
 * @brief  补 CRLF 并发送组帧缓冲
 *
 * @param  len 组帧长度，不含 CRLF
 * @return 0: 成功, -4: 超长或发送失败
 */
static int app_fct_send_buffer(int len)
{
    if (!g_initialized)
    {
        return -4;
    }

    /* 预留 CRLF 后仍超长则整帧放弃；同时不得超过协议单行上限 */
    if (len < 0 || ((uint32_t)len + 2U) > (uint32_t)APP_FCT_TX_BUF_SIZE ||
        ((uint32_t)len + 2U) > (uint32_t)APP_FCT_LINE_MAX)
    {
        return -4;
    }

    g_tx_buf[len]      = '\r';
    g_tx_buf[len + 1U] = '\n';
    len += 2;

    if (drv_fct_send(g_tx_buf, (uint32_t)len) != 0)
    {
        return -4;
    }

    return 0;
}

/**
 * @brief  组帧并发送一条 SNAP
 *
 * @return 0: 成功, -4: 组帧超长或发送失败
 * @note   固定字段全部放不下时不会发送；扩展字段放不下时整项跳过，
 *         保证固定字段和行尾完整。
 */
static int app_fct_send_snap(void)
{
    const app_fct_station_t *st = &g_station;
    char                     code[8];
    uint16_t                 rage;
    uint32_t                 i;
    int                      len;

    /* res=NONE 时 code 固定为 - */
    if (st->res == APP_FCT_RESULT_NONE)
    {
        code[0] = '-';
        code[1] = '\0';
    }
    else
    {
        snprintf(code, sizeof(code), "%u", (unsigned int)st->code);
    }

    rage = app_fct_rage_seconds(st);

    len = snprintf((char *)g_tx_buf, APP_FCT_TX_BUF_SIZE,
                   "#FCT,%s,%u,%u,SNAP,state=%s,sn=%s,res=%s,code=%s,rid=%lu,rage=%u",
                   APP_FCT_TOOL_NUM,
                   (unsigned int)APP_FCT_PROTOCOL_VERSION,
                   (unsigned int)APP_FCT_STATION,
                   (st->state == APP_FCT_STATE_TESTING) ? "TESTING" : "IDLE",
                   (st->sn[0] != '\0') ? st->sn : "-",
                   app_fct_result_name(st->res),
                   code,
                   (unsigned long)st->rid,
                   (unsigned int)rage);

    /* 固定字段都放不下时整帧不发送 */
    if (len < 0 || (uint32_t)len >= (uint32_t)APP_FCT_TX_BUF_SIZE)
    {
        return -4;
    }

    for (i = 0; i < (uint32_t)APP_FCT_EXT_MAX; i++)
    {
        uint32_t need;

        /* 空槽跳过 */
        if (!st->ext[i].used)
        {
            continue;
        }

        /* ",key=value" 加 CRLF 所需的字节数 */
        need = 1U + (uint32_t)strlen(st->ext[i].key) + 1U +
               (uint32_t)strlen(st->ext[i].value) + 2U;
        /* 剩余空间不足，整项跳过，保证固定字段和行尾完整 */
        if (((uint32_t)len + need) > (uint32_t)APP_FCT_TX_BUF_SIZE)
        {
            break;
        }

        len += snprintf((char *)g_tx_buf + len,
                        (size_t)((uint32_t)APP_FCT_TX_BUF_SIZE - (uint32_t)len),
                        ",%s=%s", st->ext[i].key, st->ext[i].value);
    }

    if (app_fct_send_buffer(len) != 0)
    {
        return -4;
    }

    /* 本帧已带上终值，计入可见帧数，同时作为下一帧的 rage */
    if (g_station.res != APP_FCT_RESULT_NONE)
    {
        g_station.result_frames++;
    }

    return 0;
}

/**
 * @brief  组帧并发送一条 LOG
 *
 * @param  level   日志级别
 * @param  text    日志文本
 * @return 0: 成功, -4: 组帧超长或发送失败
 */
static int app_fct_send_log(app_fct_log_level_t level, const char *text)
{
    char clean[APP_FCT_LOG_TEXT_MAX + 1];
    int  len;

    /* 先清洗成协议允许的可打印 ASCII，再组帧 */
    app_fct_clean_text(clean, (uint32_t)sizeof(clean), text);

    len = snprintf((char *)g_tx_buf, APP_FCT_TX_BUF_SIZE,
                   "#FCT,%s,%u,%u,LOG,%c,%s",
                   APP_FCT_TOOL_NUM,
                   (unsigned int)APP_FCT_PROTOCOL_VERSION,
                   (unsigned int)APP_FCT_STATION,
                   g_log_level_char[level],
                   clean);

    if (len < 0 || (uint32_t)len >= (uint32_t)APP_FCT_TX_BUF_SIZE)
    {
        return -4;
    }

    return app_fct_send_buffer(len);
}

/****************************************************************************/
/*								EOF											*/
/****************************************************************************/
