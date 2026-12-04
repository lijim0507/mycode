#ifndef __CANIF_CONFIG_H_
#define __CANIF_CONFIG_H_

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* 接收任务无帧时阻塞的超时；不要设为 0，否则任务空转 */
#ifndef CANIF_RX_TIMEOUT_MS
#define CANIF_RX_TIMEOUT_MS       10
#endif

/* bus-off 后两次恢复尝试的最小间隔 */
#ifndef CANIF_RECOVERY_POLL_MS
#define CANIF_RECOVERY_POLL_MS    100
#endif

/* 接收任务栈按字节计（ESP-IDF） */
#ifndef CANIF_RX_TASK_STACK
#define CANIF_RX_TASK_STACK       3072
#endif

#ifndef CANIF_RX_TASK_PRIO
#define CANIF_RX_TASK_PRIO        10
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
