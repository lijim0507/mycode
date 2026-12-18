#ifndef __CANIF_CONFIG_H_
#define __CANIF_CONFIG_H_

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* canif_process() 每次最多排空的 RX 帧数，避免饿死 TX/bus-off */
#ifndef CANIF_RX_BURST
#define CANIF_RX_BURST            8
#endif

#if CANIF_RX_BURST < 1
#error "CANIF_RX_BURST must be at least 1"
#endif

/* canif_process() 调用 port send 的超时；0 = 非阻塞，忙时下一轮重试 */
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

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
