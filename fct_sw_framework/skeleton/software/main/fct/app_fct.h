#ifndef __APP_FCT_H
#define __APP_FCT_H

#include <stdint.h>

/* 工装编号，对应协议 §2.1 的 toolNum：1~64 个 ASCII 字符，只允许字母、
 * 数字、'-'、'_'、'.'，不得为单独的 "-"。一台工装固定一个编号，运行期
 * 不提供切换接口；出厂前按工装铭牌改这里，或编译选项中用
 * -DAPP_FCT_TOOL_NUM="\"09_05_000001\"" 覆盖 */
#ifndef APP_FCT_TOOL_NUM
#define APP_FCT_TOOL_NUM "09_FT_XX_0001"
#endif

/* 本模块按单工位实现：上报帧的 station 字段固定为 1 */

/* 快照发送间隔，单位：毫秒。协议默认每秒一条，快速工装可缩短到 200ms，
 * 运行中固定不变；上报任务按该间隔发帧，rage 按实际帧数换算 */
#define APP_FCT_SNAP_PERIOD_MS 200U

/* SN 最大字符数（协议 1~64） */
#define APP_FCT_SN_MAX 64U

/* 单条 LOG 文本最大字节数（协议 1~256） */
#define APP_FCT_LOG_TEXT_MAX 256U

/* 扩展字段槽位数（协议最多 4 个） */
#define APP_FCT_EXT_MAX 4U

/* 扩展字段键名最大长度（协议 1~16） */
#define APP_FCT_EXT_KEY_MAX 16U

/* 扩展字段值最大字符数（协议 1~32） */
#define APP_FCT_EXT_VALUE_MAX 32U

/* 组帧缓冲区大小；协议单行上限 1024 字节（含 CRLF） */
#define APP_FCT_TX_BUF_SIZE 512U

/* 终值 OK 固定使用的错误码 */
#define APP_FCT_ERROR_CODE_NONE 0U

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief LOG 级别，对应协议 I/W/E/D
 */
typedef enum
{
    APP_FCT_LOG_LEVEL_INFO = 0, /* I */
    APP_FCT_LOG_LEVEL_WARN,     /* W */
    APP_FCT_LOG_LEVEL_ERROR,    /* E */
    APP_FCT_LOG_LEVEL_DEBUG,    /* D */
} app_fct_log_level_t;

/**
 * @brief 判定结果，对应协议 SNAP 的 res 字段
 */
typedef enum
{
    APP_FCT_RESULT_NONE = 0, /* 未判定 */
    APP_FCT_RESULT_OK,       /* 通过 */
    APP_FCT_RESULT_NG,       /* 不通过 */
} app_fct_result_t;

/**
 * @brief 初始化 FCT 上报
 *
 * 初始化上位机串口和协议状态，并发送首帧快照。成功后由 app_fct_task()
 * 按 APP_FCT_SNAP_PERIOD_MS 周期发帧；各接口内部用 app_rtos_fct_lock()
 * 串行化，可在任务上下文调用（不可在中断里调用）。
 *
 * @return 0 成功；-1 编译期配置非法；-3 串口初始化失败；-4 首帧发送失败
 */
int32_t app_fct_init(void);

/**
 * @brief 反初始化 FCT 上报
 *
 * @return 0 成功
 */
int32_t app_fct_deinit(void);

/**
 * @brief 发送一帧工位快照
 *
 * 由上报任务按 APP_FCT_SNAP_PERIOD_MS 周期调用；IDLE 状态也照发。
 */
void app_fct_poll(void);

/**
 * @brief 上报任务入口，供 app_rtos 创建任务
 *
 * @param p_arg 未使用，固定传 NULL
 */
void app_fct_task(void *p_arg);

/**
 * @brief 开始一轮测试：IDLE -> TESTING，并立即补一帧 TESTING 快照
 *
 * @return 0 成功；-1 未初始化；-3 不在 IDLE，或上一轮终值可见窗口未满足
 */
int32_t app_fct_start(void);

/**
 * @brief 结束本轮测试：TESTING -> IDLE
 *
 * @return 0 成功；-1 未初始化；-3 不在 TESTING
 *
 * @note 未产生终值时 res 保持 NONE（中止不算 NG）；已有终值则继续上报。
 */
int32_t app_fct_end(void);

/**
 * @brief 上报本轮终值 OK
 *
 * @return 0 成功；-1 未初始化；-3 不在 TESTING 或本轮已产生终值
 */
int32_t app_fct_result_ok(void);

/**
 * @brief 上报本轮终值 NG
 *
 * @param err_code 错误码，1~99 为工装/流程码
 * @return 0 成功；-1 未初始化；-2 错误码为 0；-3 不在 TESTING 或已产生终值
 */
int32_t app_fct_result_ng(uint16_t err_code);

/**
 * @brief 发送一条过程 LOG
 *
 * @param level 日志级别，对应协议 I/W/E/D
 * @param p_text 日志内容，只读
 * @return 0 成功；-1 未初始化；-2 参数非法；-3 不在 TESTING 或已判定；
 *         -4 发送失败
 */
int32_t app_fct_log(app_fct_log_level_t level, const char *p_text);

/**
 * @brief 按 printf 格式发送一条过程 LOG
 *
 * @param level 日志级别
 * @param p_fmt 格式字符串，不能为 NULL
 * @param ... 格式参数
 * @return 0 成功，其余同 app_fct_log()
 */
int32_t app_fct_logf(app_fct_log_level_t level, const char *p_fmt, ...);

/**
 * @brief 设置被测设备 SN
 *
 * @param sn SN 原文；NULL、空串或 "-" 表示工装不提供 SN
 * @return 0 成功；-1 未初始化；-2 参数非法；-3 状态不允许
 */
int32_t app_fct_set_sn(const char *sn);

/**
 * @brief 设置或移除一个扩展字段
 *
 * @param key 键名；value 为 NULL 表示移除
 * @return 0 成功；-1 未初始化；-2 参数非法
 */
int32_t app_fct_set_ext(const char *key, const char *value);

/**
 * @brief 清空全部扩展字段
 *
 * @return 0 成功；-1 未初始化
 */
int32_t app_fct_clear_ext(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_FCT_H */
