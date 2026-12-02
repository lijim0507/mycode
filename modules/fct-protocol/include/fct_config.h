#ifndef __FCT_CONFIG_H_
#define __FCT_CONFIG_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* 以下为编译期配置，可在编译选项中用 -D 覆盖 */

/* FCT 型号，对应协议 fctType 字段，十进制 1~255；0 保留为未知。
 * 协议要求一台工装只测一种型号，运行期不提供切换接口。 */
#ifndef FCT_MODEL_TYPE
#define FCT_MODEL_TYPE              1U
#endif

/* 工位数量，工位号固定为 1~FCT_STATION_COUNT，协议上限 255 */
#ifndef FCT_STATION_COUNT
#define FCT_STATION_COUNT           1U
#endif

/* 快照发送由调用方的任务/循环周期驱动：协议约定每工位每秒一条，
 * 调用方按 1 秒周期调用 fct_poll() 即可，模块内部不计时 */

/* 终值最短可见帧数：终值产生后至少成功上报这么多帧，
 * 才允许换 SN 或开始新一轮。按 1 秒周期调用时同时也满足协议
 * “至少 3 帧或 1 秒（取较长者）”的要求 */
#ifndef FCT_RESULT_MIN_FRAMES
#define FCT_RESULT_MIN_FRAMES       3U
#endif

/* 工装上报 SN 转义后的最大字节数；空串表示工装不提供 SN */
#ifndef FCT_SN_MAX
#define FCT_SN_MAX                  64U
#endif

/* 单条 LOG 文本最大字节数，超出截断 */
#ifndef FCT_LOG_TEXT_MAX
#define FCT_LOG_TEXT_MAX            256U
#endif

/* 每工位扩展字段槽位数 */
#ifndef FCT_EXT_MAX
#define FCT_EXT_MAX                 4U
#endif

/* 扩展字段键名最大长度（小写字母、数字、下划线） */
#ifndef FCT_EXT_KEY_MAX
#define FCT_EXT_KEY_MAX             16U
#endif

/* 扩展字段值转义后的最大字节数 */
#ifndef FCT_EXT_VALUE_MAX
#define FCT_EXT_VALUE_MAX           32U
#endif

/* 组帧缓冲区大小；协议单行上限 1024 字节（含 CRLF） */
#ifndef FCT_TX_BUF_SIZE
#define FCT_TX_BUF_SIZE             512U
#endif

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
