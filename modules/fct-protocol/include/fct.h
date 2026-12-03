#ifndef __FCT_H_
#define __FCT_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>

#include "fct_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

#define FCT_ERROR_CODE_NONE         0U      /* 终值 OK 固定使用的错误码 */

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief  LOG 级别，对应协议 LEVEL 单字母缩写
 */
typedef enum
{
    FCT_LOG_INFO = 0,   /* I */
    FCT_LOG_WARN,       /* W */
    FCT_LOG_ERROR,      /* E */
    FCT_LOG_DEBUG,      /* D */
} fct_log_level_t;

/**
 * @brief  工位判定结果，对应协议 SNAP 的 res 字段
 */
typedef enum
{
    FCT_RESULT_NONE = 0,    /* 未判定 */
    FCT_RESULT_OK,          /* 通过 */
    FCT_RESULT_NG,          /* 不通过 */
} fct_result_t;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/*
 * 返回值约定：
 *    0: 成功
 *   -1: 模块未初始化或编译期配置无效
 *   -2: 参数错误
 *   -3: 当前状态不允许该操作（含终值可见窗口未满足）
 *   -4: 组帧超长或发送失败
 *
 * 模块为单实例，内部不加锁；所有 fct_xxx() 需在同一上下文调用。
 */

/**
 * @brief  初始化 FCT 模块
 *
 * 内部调用 fct_port_get_driver() 初始化平台串口，并按 fct_config.h 的
 * FCT_TOOL_NUM / FCT_STATION_COUNT 建立工位状态。所有工位从 IDLE、
 * res=NONE、rid=0 开始，并在返回前立即各发一帧 res=NONE 快照，满足协议
 * “工装初始化完成后立即开始周期发送”的要求；因此初始化成功后可直接
 * 开始测试或产生终值。
 *
 * @return 0: 成功, -1: 配置无效, -2: port 驱动无效, -3: 串口初始化失败,
 *         -4: 首帧快照发送失败（已回滚初始化）
 * @note   模块为单实例，重复调用会先反初始化。
 */
int fct_init(void);

/**
 * @brief  反初始化 FCT 模块
 *
 * @return 0: 成功
 */
int fct_deinit(void);

/**
 * @brief  轮询发送工位快照
 *
 * 每次调用为每个工位各发送一帧 SNAP，IDLE 状态也照常发送。模块内部不计时、
 * 不主动插帧，状态变化只在下一帧快照中体现；调用方（如 RTOS 任务）直接以
 * FCT_SNAP_PERIOD_MS 作为调用周期。终值年龄 rage 和终值可见窗口都按
 * “帧数 × FCT_SNAP_PERIOD_MS”换算，调用周期偏离该值时结果不再准确。
 *
 * @return 0: 成功, -1: 模块未初始化, -4: 有快照发送失败（该工位下次调用重试）
 */
int fct_poll(void);

/**
 * @brief  设置工位当前被测设备的 SN
 *
 * @param  station 工位号，1~FCT_STATION_COUNT
 * @param  sn      SN 原文；NULL、空串或 "-" 表示工装不提供 SN，上报 sn=-
 * @return 0: 成功, -1: 未初始化, -2: 工位号或 SN 非法,
 *         -3: 工位处于 TESTING，或终值可见窗口未满足
 * @note   SN 只允许字母、数字、'-'、'_'、'.'，最长 FCT_SN_MAX 字符，
 *         不做转义。SN 变化会按协议清空该工位当前终值（res=NONE、
 *         code=-、rage=0，rid 不变）。协议禁止在 state=TESTING 期间
 *         改变 SN，需先调用 fct_end()；上一轮终值还需先满足可见窗口。
 */
int fct_set_sn(uint8_t station, const char *sn);

/**
 * @brief  开始一轮测试：IDLE -> TESTING
 *
 * @param  station 工位号，1~FCT_STATION_COUNT
 * @return 0: 成功, -1: 未初始化, -2: 工位号非法,
 *         -3: 工位不在 IDLE，或上一轮终值的可见窗口未满足
 * @note   开始新轮次会清空上一轮终值，rid 保持不变。
 */
int fct_start(uint8_t station);

/**
 * @brief  发送一条过程 LOG
 *
 * @param  station 工位号，1~FCT_STATION_COUNT
 * @param  level   日志级别，对应协议 I/W/E/D
 * @param  text    日志内容，只读，不会被修改
 * @return 0: 成功, -1: 未初始化, -2: 参数错误,
 *         -3: 工位不在 TESTING 或本轮已产生终值, -4: 发送失败
 * @note   非可打印 ASCII 字节（含中文、CR/LF）逐个替换为 '?'，
 *         超过 FCT_LOG_TEXT_MAX 的部分截断；半角逗号是 LOG 文本的合法字符。
 *         协议只认 state=TESTING 且本轮尚未判定期间的 LOG，LOG 关联该工位
 *         最近一次 SNAP；调用方应保证 fct_start() 后的第一帧 TESTING 快照
 *         已经发出，再调用 fct_log()。
 */
int fct_log(uint8_t station, fct_log_level_t level, const char *text);

/**
 * @brief  按 printf 格式发送一条过程 LOG
 *
 * @param  station 工位号，1~FCT_STATION_COUNT
 * @param  level   日志级别
 * @param  fmt     格式字符串，不能为 NULL
 * @param  ...     格式参数
 * @return 0: 成功, 其余同 fct_log()
 */
int fct_logf(uint8_t station, fct_log_level_t level, const char *fmt, ...);

/**
 * @brief  产生本轮终值：更新 res / code / rid，并开始累计可见窗口
 *
 * @param  station    工位号，1~FCT_STATION_COUNT
 * @param  result     FCT_RESULT_OK 或 FCT_RESULT_NG
 * @param  error_code 错误码，十进制 uint16；OK 固定 FCT_ERROR_CODE_NONE，
 *                    NG 必须非 0
 * @return 0: 成功, -1: 未初始化, -2: 工位号非法、结果与错误码矛盾,
 *         -3: 工位不在 TESTING，或本轮已产生终值
 * @note   一轮测试只产生一次终值；终值产生后由 fct_poll() 持续重复上报
 *         res/code/rid/rage，直到 SN 变化或开始新一轮。
 */
int fct_result(uint8_t station, fct_result_t result, uint16_t error_code);

/**
 * @brief  结束本轮测试：TESTING -> IDLE
 *
 * @param  station 工位号，1~FCT_STATION_COUNT
 * @return 0: 成功, -1: 未初始化, -2: 工位号非法, -3: 工位不在 TESTING
 * @note   未产生终值时 res 保持 NONE（中止不算 NG）；已有终值则继续保留上报。
 */
int fct_end(uint8_t station);

/**
 * @brief  设置或移除一个扩展字段
 *
 * @param  station 工位号，1~FCT_STATION_COUNT
 * @param  key     键名，1~FCT_EXT_KEY_MAX 字节，只允许小写字母、数字、下划线，
 *                 且不能与固定字段（state/sn/res/code/rid/rage）重名
 * @param  value   值原文；NULL 表示移除该键；1~FCT_EXT_VALUE_MAX 个可打印
 *                 ASCII 字符，不能含逗号
 * @return 0: 成功, -1: 未初始化, -2: 参数错误、键名/值非法或槽位已满
 * @note   扩展字段仅用于展示，不参与判定；同一工位内键名唯一；值不做转义。
 */
int fct_set_ext(uint8_t station, const char *key, const char *value);

/**
 * @brief  清空工位的全部扩展字段
 *
 * @param  station 工位号，1~FCT_STATION_COUNT
 * @return 0: 成功, -1: 未初始化, -2: 工位号非法
 */
int fct_clear_ext(uint8_t station);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
