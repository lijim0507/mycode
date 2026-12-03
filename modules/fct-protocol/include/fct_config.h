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

/* 工装编号，对应协议 §2.1 的 toolNum：1~64 个 ASCII 字符，
 * 只允许字母、数字、'-'、'_'、'.'，不得为单独的 "-"。
 * 一台工装固定一个编号，运行期不提供切换接口。
 * 编译选项中覆盖：-DFCT_TOOL_NUM='"09_05_001309"' */
#ifndef FCT_TOOL_NUM
#define FCT_TOOL_NUM                "FCT_0001"
#endif

/* 工位数量，工位号固定为 1~FCT_STATION_COUNT，协议上限 255 */
#ifndef FCT_STATION_COUNT
#define FCT_STATION_COUNT           1U
#endif

/* 快照发送间隔（毫秒）：协议默认每秒一条，快速工装可缩短到 200 毫秒，
 * 运行中固定不变。调用方的任务/循环直接用它作为 fct_poll() 的周期；
 * 模块内部不计时，rage 和终值可见窗口都按“帧数 × 本间隔”换算 */
#ifndef FCT_SNAP_PERIOD_MS
#define FCT_SNAP_PERIOD_MS          1000U
#endif

/* SN 最大字符数（协议 1~64）；空串表示工装不提供 SN */
#ifndef FCT_SN_MAX
#define FCT_SN_MAX                  64U
#endif

/* 单条 LOG 文本最大字节数（协议 1~256），超出截断 */
#ifndef FCT_LOG_TEXT_MAX
#define FCT_LOG_TEXT_MAX            256U
#endif

/* 每工位扩展字段槽位数（协议最多 4 个） */
#ifndef FCT_EXT_MAX
#define FCT_EXT_MAX                 4U
#endif

/* 扩展字段键名最大长度（协议 1~16 字节） */
#ifndef FCT_EXT_KEY_MAX
#define FCT_EXT_KEY_MAX             16U
#endif

/* 扩展字段值最大字符数（协议 1~32） */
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
