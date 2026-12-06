#ifndef __CANIF_CONFIG_H_
#define __CANIF_CONFIG_H_

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* CanIf 任务无帧时阻塞的超时；不要设为 0，否则任务空转 */
#ifndef CANIF_RX_TIMEOUT_MS
#define CANIF_RX_TIMEOUT_MS       10
#endif

/* CanIf 任务调用 port send 的超时；0 = 非阻塞，忙时下一轮重试 */
#ifndef CANIF_TX_TIMEOUT_MS
#define CANIF_TX_TIMEOUT_MS       0
#endif

/* 每个 CanIf 实例的 Tx 队列深度 */
#ifndef CANIF_TX_QUEUE_SIZE
#define CANIF_TX_QUEUE_SIZE       8
#endif

#if CANIF_TX_QUEUE_SIZE < 1
#error "CANIF_TX_QUEUE_SIZE must be at least 1"
#endif

/* bus-off 后两次恢复尝试的最小间隔 */
#ifndef CANIF_RECOVERY_POLL_MS
#define CANIF_RECOVERY_POLL_MS    100
#endif

/* 单次 bus-off 恢复调用的超时提示，具体实现可忽略 */
#ifndef CANIF_RECOVERY_TIMEOUT_MS
#define CANIF_RECOVERY_TIMEOUT_MS 1000
#endif

/* CanIf 后台任务栈，单位由平台决定（ESP-IDF 下按字节） */
#ifndef CANIF_TASK_STACK
/* 兼容旧配置名 */
#ifdef CANIF_RX_TASK_STACK
#define CANIF_TASK_STACK          CANIF_RX_TASK_STACK
#else
#define CANIF_TASK_STACK          3072
#endif
#endif

/* CanIf 后台任务优先级 */
#ifndef CANIF_TASK_PRIO
/* 兼容旧配置名 */
#ifdef CANIF_RX_TASK_PRIO
#define CANIF_TASK_PRIO           CANIF_RX_TASK_PRIO
#else
#define CANIF_TASK_PRIO           10
#endif
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
