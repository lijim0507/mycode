/****************************************************************************/
/*								Includes									*/
/****************************************************************************/
#include "fct.h"
#include "fct_port.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

/****************************************************************************/
/*								Macros										*/
/****************************************************************************/

/* 帧头、固定字段等长度预留，用于校验发送缓冲是否够用 */
#define FCT_FRAME_RESERVE       48U

/* rage 上限，协议规定超过 65535 按 65535 处理 */
#define FCT_RAGE_MAX            65535U

#if ((FCT_STATION_COUNT) < 1U) || ((FCT_STATION_COUNT) > 255U)
#error "FCT_STATION_COUNT must be in range 1..255"
#endif

#if ((FCT_SN_MAX) < 1U) || ((FCT_LOG_TEXT_MAX) < 1U) || ((FCT_EXT_VALUE_MAX) < 1U)
#error "FCT_SN_MAX, FCT_LOG_TEXT_MAX and FCT_EXT_VALUE_MAX must be greater than 0"
#endif

#if ((FCT_EXT_MAX) < 1U) || ((FCT_EXT_KEY_MAX) < 1U)
#error "FCT_EXT_MAX and FCT_EXT_KEY_MAX must be greater than 0"
#endif

#if ((FCT_RESULT_MIN_FRAMES) < 1U)
#error "FCT_RESULT_MIN_FRAMES must be greater than 0"
#endif

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief  工位状态，对应协议 state 字段
 */
typedef enum
{
    FCT_STATE_IDLE = 0,     /* 空闲，可开始新一轮 */
    FCT_STATE_TESTING,      /* 测试进行中，允许发 LOG */
} fct_state_t;

/**
 * @brief  一个扩展字段槽位
 */
typedef struct
{
    char   key[FCT_EXT_KEY_MAX + 1];     /* 已校验的键名 */
    char   value[FCT_EXT_VALUE_MAX + 1]; /* 转义后的值 */
    bool   used;                         /* 槽位是否占用 */
} fct_ext_item_t;

/**
 * @brief  单个工位的上报状态
 */
typedef struct
{
    fct_state_t    state;               /* 快照 state 字段 */
    char           sn[FCT_SN_MAX + 1];  /* 转义后的 SN，空串表示 sn=- */
    fct_result_t   res;                 /* 最近一次终值 */
    uint16_t       code;                /* 终值错误码，res=NONE 时无意义 */
    uint32_t       rid;                 /* 最近一次终值的序号，重启归零 */
    uint32_t       result_frames;       /* 终值产生后已成功上报的帧数，兼作 rage */
    fct_ext_item_t ext[FCT_EXT_MAX];    /* 展示用扩展字段 */
} fct_station_t;

/****************************************************************************/
/*						Prototypes Of Local Functions						*/
/****************************************************************************/

static bool         fct_station_valid(uint8_t station);
static int          fct_escape_string(char *dst, uint32_t dst_size,
                                      const char *src);
static void         fct_clean_text(char *dst, uint32_t dst_size, const char *src);
static bool         fct_ext_key_valid(const char *key);
static const char  *fct_result_name(fct_result_t result);
static bool         fct_terminal_ready(const fct_station_t *st);
static void         fct_clear_terminal(fct_station_t *st);
static int          fct_send_buffer(int len);
static int          fct_send_snap(uint8_t station);
static int          fct_send_log(uint8_t station, fct_log_level_t level,
                                 const char *text);

/****************************************************************************/
/*							Global Variables								*/
/****************************************************************************/

static const fct_port_driver_t *g_driver;                       /* 平台串口驱动 */
static bool                     g_initialized;                  /* 模块是否已初始化 */
static fct_station_t            g_stations[FCT_STATION_COUNT];  /* 各工位的上报状态 */
static uint8_t                  g_tx_buf[FCT_TX_BUF_SIZE];      /* 单帧组帧缓冲 */

/* LOG 级别到协议单字母缩写的映射，下标为 fct_log_level_t */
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
 * @brief  初始化 FCT 模块
 *
 * @return 0: 成功, -1: 配置无效, -2: port 驱动无效, -3: 串口初始化失败,
 *         -4: 首帧快照发送失败（已回滚初始化）
 * @note   初始化结束前会立即为每个工位各发一帧 res=NONE 快照，满足协议的
 *         重启首帧要求，调用方随后可以立刻开始测试或产生终值。
 *         模块为单实例，重复调用会先反初始化。
 */
int fct_init(void)
{
    const fct_port_driver_t *driver;
    uint32_t                 i;

    /* 型号 0 保留给未知 */
    if ((uint32_t)FCT_MODEL_TYPE == 0U || (uint32_t)FCT_MODEL_TYPE > 255U)
    {
        return -1;
    }

    /* 缓冲至少要容纳最长 LOG 和带最长 SN 的 SNAP 固定部分；
     * 同时不能超过协议单行上限 1024 字节 */
    if ((uint32_t)FCT_TX_BUF_SIZE <= (uint32_t)FCT_LOG_TEXT_MAX + FCT_FRAME_RESERVE ||
        (uint32_t)FCT_TX_BUF_SIZE <= (uint32_t)FCT_SN_MAX + FCT_FRAME_RESERVE ||
        (uint32_t)FCT_TX_BUF_SIZE > 1024U)
    {
        return -1;
    }

    /* 已在运行则先释放旧实例 */
    if (g_initialized)
    {
        fct_deinit();
    }

    /* port 必须提供初始化和发送两个最小接口 */
    driver = fct_port_get_driver();
    if (driver == NULL || driver->init == NULL || driver->send == NULL)
    {
        return -2;
    }

    /* 硬件初始化失败时不保留半成品状态 */
    if (driver->init() != 0)
    {
        return -3;
    }

    /* 所有工位回到上电初始状态：state=IDLE、res=NONE、rid=0 */
    memset(g_stations, 0, sizeof(g_stations));

    g_driver      = driver;
    g_initialized = true;

    /* 初始化完成即发出首帧 res=NONE 快照：上位机先看到 NONE 才会把 rid
     * 基线归零，之后重启产生的第一个结果才不会被当成旧结果丢弃。
     * 首帧都发不出去说明串口不可用，回滚初始化交回调用方处理 */
    for (i = 0; i < (uint32_t)FCT_STATION_COUNT; i++)
    {
        if (fct_send_snap((uint8_t)(i + 1U)) != 0)
        {
            fct_deinit();
            return -4;
        }
    }

    return 0;
}

/**
 * @brief  反初始化 FCT 模块
 *
 * @return 0: 成功
 */
int fct_deinit(void)
{
    /* 未初始化时直接返回 */
    if (!g_initialized)
    {
        return 0;
    }

    if (g_driver != NULL && g_driver->deinit != NULL)
    {
        g_driver->deinit();
    }

    /* 清掉所有工位状态，避免残留 SN / 终值 */
    memset(g_stations, 0, sizeof(g_stations));
    g_driver      = NULL;
    g_initialized = false;

    return 0;
}

/**
 * @brief  发送一轮工位快照
 *
 * @return 0: 成功, -1: 模块未初始化, -4: 有快照发送失败（该工位下次调用重试）
 * @note   每次调用为每个工位各发一帧，发送节奏完全由调用方的任务/循环周期决定，
 *         模块内部不计时；状态变化只在下一帧快照中体现，不额外插帧。
 */
int fct_poll(void)
{
    uint32_t i;
    int      rc = 0;
    int      ret;

    if (!g_initialized || g_driver == NULL)
    {
        return -1;
    }

    for (i = 0; i < (uint32_t)FCT_STATION_COUNT; i++)
    {
        ret = fct_send_snap((uint8_t)(i + 1U));
        if (ret != 0)
        {
            /* 单个工位失败不影响其它工位，该工位下次调用重试 */
            rc = ret;
        }
    }

    return rc;
}

/**
 * @brief  设置工位当前被测设备的 SN
 *
 * @param  station 工位号，1~FCT_STATION_COUNT
 * @param  sn      SN 原文；NULL、空串或 "-" 表示不提供 SN
 * @return 0: 成功, -1: 未初始化, -2: 参数错误,
 *         -3: 本轮已产生终值，或终值可见窗口未满足
 */
int fct_set_sn(uint8_t station, const char *sn)
{
    fct_station_t *st;
    char           escaped[FCT_SN_MAX + 1];
    const char    *src;
    int            len;

    if (!g_initialized)
    {
        return -1;
    }

    if (!fct_station_valid(station))
    {
        return -2;
    }

    /* "-" 是协议里的“无”，不保存为字面 SN */
    src = (sn == NULL) ? "" : sn;
    if (strcmp(src, "-") == 0)
    {
        src = "";
    }

    /* 转义后超过 FCT_SN_MAX 视为非法 SN */
    len = fct_escape_string(escaped, (uint32_t)sizeof(escaped), src);
    if (len < 0)
    {
        return -2;
    }

    st = &g_stations[station - 1U];

    /* SN 未变化时无需更新，也不触碰终值 */
    if (strcmp(st->sn, escaped) == 0)
    {
        return 0;
    }

    /* 本轮已判定（TESTING 且已有终值）后不允许换 SN，保证一轮只产生一次终值；
     * 轮次结束后终值仍在保留上报，但此时允许换 SN 清掉它 */
    if (st->state == FCT_STATE_TESTING && st->res != FCT_RESULT_NONE)
    {
        return -3;
    }

    /* SN 变化会清空终值，必须等终值满足最短可见窗口 */
    if (!fct_terminal_ready(st))
    {
        return -3;
    }

    /* SN 变化即按协议清空终值（rid 不变），下一帧快照即可体现 */
    fct_clear_terminal(st);
    memcpy(st->sn, escaped, (size_t)len + 1U);

    return 0;
}

/**
 * @brief  开始一轮测试：IDLE -> TESTING
 *
 * @param  station 工位号，1~FCT_STATION_COUNT
 * @return 0: 成功, -1: 未初始化, -2: 参数错误, -3: 状态或可见窗口不允许
 */
int fct_start(uint8_t station)
{
    fct_station_t *st;

    if (!g_initialized)
    {
        return -1;
    }

    if (!fct_station_valid(station))
    {
        return -2;
    }

    st = &g_stations[station - 1U];

    /* 只有 IDLE 才能开始新的一轮 */
    if (st->state != FCT_STATE_IDLE)
    {
        return -3;
    }

    /* 上一轮终值必须先满足可见窗口，避免上位机漏记 */
    if (!fct_terminal_ready(st))
    {
        return -3;
    }

    /* 进入新的一轮时清掉上一轮终值，rid 保持不变 */
    fct_clear_terminal(st);
    st->state = FCT_STATE_TESTING;

    return 0;
}

/**
 * @brief  发送一条过程 LOG
 *
 * @param  station 工位号，1~FCT_STATION_COUNT
 * @param  level   日志级别
 * @param  text    日志内容
 * @return 0: 成功, -1: 未初始化, -2: 参数错误, -3: 状态不允许, -4: 发送失败
 */
int fct_log(uint8_t station, fct_log_level_t level, const char *text)
{
    fct_station_t *st;

    if (!g_initialized)
    {
        return -1;
    }

    if (!fct_station_valid(station) || text == NULL ||
        level < FCT_LOG_INFO || level > FCT_LOG_DEBUG)
    {
        return -2;
    }

    st = &g_stations[station - 1U];

    /* LOG 只应出现在该工位 TESTING 且本轮尚未判定期间 */
    if (st->state != FCT_STATE_TESTING || st->res != FCT_RESULT_NONE)
    {
        return -3;
    }

    return fct_send_log(station, level, text);
}

/**
 * @brief  按 printf 格式发送一条过程 LOG
 *
 * @param  station 工位号，1~FCT_STATION_COUNT
 * @param  level   日志级别
 * @param  fmt     格式字符串
 * @return 0: 成功, 其余同 fct_log()
 */
int fct_logf(uint8_t station, fct_log_level_t level, const char *fmt, ...)
{
    char    text[FCT_LOG_TEXT_MAX + 1];
    va_list args;

    if (!g_initialized)
    {
        return -1;
    }

    if (!fct_station_valid(station) || fmt == NULL ||
        level < FCT_LOG_INFO || level > FCT_LOG_DEBUG)
    {
        return -2;
    }

    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);

    return fct_log(station, level, text);
}

/**
 * @brief  产生本轮终值
 *
 * @param  station    工位号，1~FCT_STATION_COUNT
 * @param  result     FCT_RESULT_OK 或 FCT_RESULT_NG
 * @param  error_code 错误码，OK 固定 0，NG 必须非 0
 * @return 0: 成功, -1: 未初始化, -2: 参数错误, -3: 状态不允许
 */
int fct_result(uint8_t station, fct_result_t result, uint16_t error_code)
{
    fct_station_t *st;

    if (!g_initialized)
    {
        return -1;
    }

    if (!fct_station_valid(station))
    {
        return -2;
    }

    /* 只有 OK / NG 算终值，NONE 不能主动上报 */
    if (result != FCT_RESULT_OK && result != FCT_RESULT_NG)
    {
        return -2;
    }

    /* 协议要求 OK 对应 0、NG 对应非 0，矛盾组合直接拒绝 */
    if ((result == FCT_RESULT_OK) != (error_code == FCT_ERROR_CODE_NONE))
    {
        return -2;
    }

    st = &g_stations[station - 1U];

    /* 一轮只判定一次：TESTING 期间 res 已有值即本轮已判定。
     * 首帧 res=NONE 快照已在 fct_init() 发出，无需再检查发送状态 */
    if (st->state != FCT_STATE_TESTING || st->res != FCT_RESULT_NONE)
    {
        return -3;
    }

    /* 记录终值并开始累计可见窗口：rid 加一，帧数清零，
     * 从下一帧快照开始重复上报 */
    st->res           = result;
    st->code          = error_code;
    st->rid++;              /* rid 只在重启和产生终值时变化 */
    st->result_frames = 0;

    return 0;
}

/**
 * @brief  结束本轮测试：TESTING -> IDLE
 *
 * @param  station 工位号，1~FCT_STATION_COUNT
 * @return 0: 成功, -1: 未初始化, -2: 参数错误, -3: 状态不允许
 * @note   未产生终值时 res 保持 NONE；已有终值则继续保留上报。
 */
int fct_end(uint8_t station)
{
    fct_station_t *st;

    if (!g_initialized)
    {
        return -1;
    }

    if (!fct_station_valid(station))
    {
        return -2;
    }

    st = &g_stations[station - 1U];

    /* 只有进行中的轮次才能结束 */
    if (st->state != FCT_STATE_TESTING)
    {
        return -3;
    }

    /* 终值继续保留上报，这里只回落状态；
     * 结束后 res 仍是 OK/NG，但 state=IDLE 已能区分“本轮已结束” */
    st->state = FCT_STATE_IDLE;

    return 0;
}

/**
 * @brief  设置或移除一个扩展字段
 *
 * @param  station 工位号，1~FCT_STATION_COUNT
 * @param  key     键名
 * @param  value   值原文；NULL 表示移除
 * @return 0: 成功, -1: 未初始化, -2: 参数错误、键名非法或槽位已满
 */
int fct_set_ext(uint8_t station, const char *key, const char *value)
{
    fct_station_t *st;
    char           escaped[FCT_EXT_VALUE_MAX + 1];
    uint32_t       i;
    uint32_t       free_slot = FCT_EXT_MAX;
    int            len;

    if (!g_initialized)
    {
        return -1;
    }

    if (!fct_station_valid(station) || !fct_ext_key_valid(key))
    {
        return -2;
    }

    st = &g_stations[station - 1U];

    /* value 为 NULL 时删除同键槽位 */
    if (value == NULL)
    {
        for (i = 0; i < (uint32_t)FCT_EXT_MAX; i++)
        {
            if (st->ext[i].used && strcmp(st->ext[i].key, key) == 0)
            {
                memset(&st->ext[i], 0, sizeof(st->ext[i]));
            }
        }

        return 0;
    }

    /* 空值没有展示意义，按参数错误处理 */
    if (value[0] == '\0')
    {
        return -2;
    }

    /* 转义后超过 FCT_EXT_VALUE_MAX 视为非法值 */
    len = fct_escape_string(escaped, (uint32_t)sizeof(escaped), value);
    if (len < 0)
    {
        return -2;
    }

    /* 遍历已有槽位：同键直接覆盖，同时记住第一个空槽 */
    for (i = 0; i < (uint32_t)FCT_EXT_MAX; i++)
    {
        if (st->ext[i].used && strcmp(st->ext[i].key, key) == 0)
        {
            memcpy(st->ext[i].value, escaped, (size_t)len + 1U);
            return 0;
        }

        if (!st->ext[i].used && free_slot == (uint32_t)FCT_EXT_MAX)
        {
            free_slot = i;
        }
    }

    /* 没有空槽可用 */
    if (free_slot == (uint32_t)FCT_EXT_MAX)
    {
        return -2;
    }

    memcpy(st->ext[free_slot].key, key, strlen(key) + 1U);
    memcpy(st->ext[free_slot].value, escaped, (size_t)len + 1U);
    st->ext[free_slot].used = true;

    return 0;
}

/**
 * @brief  清空工位的全部扩展字段
 *
 * @param  station 工位号，1~FCT_STATION_COUNT
 * @return 0: 成功, -1: 未初始化, -2: 参数错误
 */
int fct_clear_ext(uint8_t station)
{
    fct_station_t *st;

    if (!g_initialized)
    {
        return -1;
    }

    if (!fct_station_valid(station))
    {
        return -2;
    }

    /* 一次性释放全部槽位 */
    st = &g_stations[station - 1U];
    memset(st->ext, 0, sizeof(st->ext));

    return 0;
}

/****************************************************************************/
/*							Static Functions    						    */
/****************************************************************************/

/**
 * @brief  校验工位号
 *
 * @param  station 工位号
 * @return true: 合法
 */
static bool fct_station_valid(uint8_t station)
{
    return (station >= 1U) && (station <= (uint8_t)FCT_STATION_COUNT);
}

/**
 * @brief  按协议 §2.3 转义字符串字段
 *
 * @param  dst      输出缓冲区
 * @param  dst_size 缓冲区字节数，含结尾 '\0'
 * @param  src      输入字符串
 * @return 转义后长度, -1: 缓冲区不足
 * @note   逗号、%、CR/LF 和其它不可打印字符写成 %XX（大写十六进制）。
 */
static int fct_escape_string(char *dst, uint32_t dst_size, const char *src)
{
    static const char hex[] = "0123456789ABCDEF";
    uint32_t          out = 0;
    uint32_t          i;

    for (i = 0; src[i] != '\0'; i++)
    {
        uint8_t ch = (uint8_t)src[i];

        /* 逗号、% 和控制/非 ASCII 字符需要写成 %XX */
        if (ch < 0x20U || ch > 0x7EU || ch == ',' || ch == '%')
        {
            if (out + 3U >= dst_size)
            {
                return -1;
            }

            dst[out++] = '%';
            dst[out++] = hex[(ch >> 4) & 0x0FU];
            dst[out++] = hex[ch & 0x0FU];
        }
        else
        {
            if (out + 1U >= dst_size)
            {
                return -1;
            }

            /* 普通可打印字符原样输出 */
            dst[out++] = (char)ch;
        }
    }

    dst[out] = '\0';
    return (int)out;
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
static void fct_clean_text(char *dst, uint32_t dst_size, const char *src)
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
 * @note  只允许小写字母、数字、下划线，长度 1~FCT_EXT_KEY_MAX，
 *         且不能与固定字段重名。
 */
static bool fct_ext_key_valid(const char *key)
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
        if (i >= (uint32_t)FCT_EXT_KEY_MAX)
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
 * @brief  结果枚举转协议文本
 *
 * @param  result 结果枚举
 * @return NONE / OK / NG
 */
static const char *fct_result_name(fct_result_t result)
{
    switch (result)
    {
        case FCT_RESULT_OK:     /* 通过 */
            return "OK";

        case FCT_RESULT_NG:     /* 不通过 */
            return "NG";

        case FCT_RESULT_NONE:   /* 未判定 */
        default:
            return "NONE";
    }
}

/**
 * @brief  计算本帧要上报的终值年龄
 *
 * @param  st 工位状态
 * @return 秒数，0~65535；res=NONE 时为 0
 * @note   模块不计时，按已上报帧数折算：调用方按协议 1 秒周期调用时，
 *         帧数即等于秒数。
 */
static uint16_t fct_rage_seconds(const fct_station_t *st)
{
    if (st->res == FCT_RESULT_NONE)
    {
        return 0;
    }

    /* 超上限按 65535 处理 */
    return (st->result_frames > (uint32_t)FCT_RAGE_MAX) ?
           (uint16_t)FCT_RAGE_MAX : (uint16_t)st->result_frames;
}

/**
 * @brief  判断终值是否已满足最短可见窗口
 *
 * @param  st 工位状态
 * @return true: 没有终值，或已达到最少上报帧数
 */
static bool fct_terminal_ready(const fct_station_t *st)
{
    /* 没有终值就没有可见性要求 */
    if (st->res == FCT_RESULT_NONE)
    {
        return true;
    }

    return st->result_frames >= (uint32_t)FCT_RESULT_MIN_FRAMES;
}

/**
 * @brief  清空终值，保留 rid
 *
 * @param  st 工位状态
 */
static void fct_clear_terminal(fct_station_t *st)
{
    st->res           = FCT_RESULT_NONE;
    st->code          = FCT_ERROR_CODE_NONE;
    st->result_frames = 0;
}

/**
 * @brief  补 CRLF 并发送组帧缓冲
 *
 * @param  len 组帧长度，不含 CRLF
 * @return 0: 成功, -4: 超长或发送失败
 */
static int fct_send_buffer(int len)
{
    if (!g_initialized || g_driver == NULL || g_driver->send == NULL)
    {
        return -4;
    }

    /* 预留 CRLF 后仍超长则整帧放弃 */
    if (len < 0 || ((uint32_t)len + 2U) > (uint32_t)FCT_TX_BUF_SIZE)
    {
        return -4;
    }

    g_tx_buf[len]      = '\r';
    g_tx_buf[len + 1U] = '\n';
    len += 2;

    if (g_driver->send(g_tx_buf, (uint32_t)len) != 0)
    {
        return -4;
    }

    return 0;
}

/**
 * @brief  组帧并发送一条 SNAP
 *
 * @param  station 工位号
 * @return 0: 成功, -4: 组帧超长或发送失败
 * @note   固定字段全部放不下时不会发送；扩展字段放不下时整项跳过，
 *         保证固定字段和行尾完整。
 */
static int fct_send_snap(uint8_t station)
{
    fct_station_t *st;
    char           code[8];
    uint16_t       rage;
    uint32_t       i;
    int            len;

    st = &g_stations[station - 1U];

    /* res=NONE 时 code 固定为 - */
    if (st->res == FCT_RESULT_NONE)
    {
        code[0] = '-';
        code[1] = '\0';
    }
    else
    {
        snprintf(code, sizeof(code), "%u", (unsigned int)st->code);
    }

    rage = fct_rage_seconds(st);

    len = snprintf((char *)g_tx_buf, FCT_TX_BUF_SIZE,
                   "#FCT,%u,2,%u,SNAP,state=%s,sn=%s,res=%s,code=%s,rid=%lu,rage=%u",
                   (unsigned int)FCT_MODEL_TYPE,
                   (unsigned int)station,
                   (st->state == FCT_STATE_TESTING) ? "TESTING" : "IDLE",
                   (st->sn[0] != '\0') ? st->sn : "-",
                   fct_result_name(st->res),
                   code,
                   (unsigned long)st->rid,
                   (unsigned int)rage);

    /* 固定字段都放不下时整帧不发送 */
    if (len < 0 || (uint32_t)len >= (uint32_t)FCT_TX_BUF_SIZE)
    {
        return -4;
    }

    for (i = 0; i < (uint32_t)FCT_EXT_MAX; i++)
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
        if (((uint32_t)len + need) > (uint32_t)FCT_TX_BUF_SIZE)
        {
            break;
        }

        len += snprintf((char *)g_tx_buf + len,
                        (size_t)((uint32_t)FCT_TX_BUF_SIZE - (uint32_t)len),
                        ",%s=%s", st->ext[i].key, st->ext[i].value);
    }

    if (fct_send_buffer(len) != 0)
    {
        return -4;
    }

    /* 本帧已带上终值，计入可见帧数，同时作为下一帧的 rage */
    if (st->res != FCT_RESULT_NONE)
    {
        st->result_frames++;
    }

    return 0;
}

/**
 * @brief  组帧并发送一条 LOG
 *
 * @param  station 工位号
 * @param  level   日志级别
 * @param  text    日志文本
 * @return 0: 成功, -4: 组帧超长或发送失败
 */
static int fct_send_log(uint8_t station, fct_log_level_t level, const char *text)
{
    char clean[FCT_LOG_TEXT_MAX + 1];
    int  len;

    /* 先清洗成协议允许的可打印 ASCII，再组帧 */
    fct_clean_text(clean, (uint32_t)sizeof(clean), text);

    len = snprintf((char *)g_tx_buf, FCT_TX_BUF_SIZE,
                   "#FCT,%u,2,%u,LOG,%c,%s",
                   (unsigned int)FCT_MODEL_TYPE,
                   (unsigned int)station,
                   g_log_level_char[level],
                   clean);

    if (len < 0 || (uint32_t)len >= (uint32_t)FCT_TX_BUF_SIZE)
    {
        return -4;
    }

    return fct_send_buffer(len);
}

/****************************************************************************/
/*								EOF											*/
/****************************************************************************/
