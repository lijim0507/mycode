#ifndef __FAULT_LOG_CONFIG_H_
#define __FAULT_LOG_CONFIG_H_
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

/* 故障摘要和冻结帧的槽位数，故障码按槽位线性查找，1~64 */
#ifndef FAULT_LOG_FAULT_MAX
#define FAULT_LOG_FAULT_MAX             16U
#endif

/* 事件环形缓冲深度，2~255 */
#ifndef FAULT_LOG_EVENT_MAX
#define FAULT_LOG_EVENT_MAX             32U
#endif

/* 开机记录环形缓冲深度，2~255 */
#ifndef FAULT_LOG_BOOT_MAX
#define FAULT_LOG_BOOT_MAX              8U
#endif

/* 冻结帧字节数，1~128；业务按需要选择快照字段 */
#ifndef FAULT_LOG_FREEZE_FRAME_SIZE
#define FAULT_LOG_FREEZE_FRAME_SIZE     32U
#endif

/* 事件和摘要合并落盘的最小间隔（毫秒），0 表示每次 poll 都落盘 */
#ifndef FAULT_LOG_FLUSH_MIN_MS
#define FAULT_LOG_FLUSH_MIN_MS          1000U
#endif

/* 写入开机记录的固件版本编码，由应用通过编译选项指定 */
#ifndef FAULT_LOG_FW_VERSION
#define FAULT_LOG_FW_VERSION            0U
#endif

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
