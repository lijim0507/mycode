#ifndef __CANIF_PORT_H_
#define __CANIF_PORT_H_

/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "can_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* 总线事件位图，由 canif_port_take_events() 返回 */
#define CANIF_PORT_EVENT_TX_OK     (1U << 0)   /* 最近一帧发送成功 */
#define CANIF_PORT_EVENT_TX_FAIL   (1U << 1)   /* 最近一帧发送失败（无应答等） */
#define CANIF_PORT_EVENT_BUS_OFF   (1U << 2)   /* 控制器处于 bus-off */

/****************************************************************************/
/*                         Exported Functions                               */
/****************************************************************************/

/**
 * @brief 获取平台 CAN 驱动实例
 */
const can_port_driver_t *canif_port_get_driver(void);

/**
 * @brief 单调毫秒时钟，供 bus-off 恢复计时
 */
uint32_t canif_port_get_ms(void);

/**
 * @brief 创建总线内部任务
 *
 * @param stack_depth 栈大小，单位由平台决定（ESP-IDF 为字节）
 * @return 0 成功，负值失败
 */
int canif_port_task_create(void (*task)(void *), void *arg,
                           const char *name,
                           uint32_t stack_depth, uint32_t priority);

/**
 * @brief 取一次总线事件（非阻塞），返回值是 CANIF_PORT_EVENT_* 的位或
 */
uint32_t canif_port_take_events(void);

/**
 * @brief 推进一次 bus-off 恢复
 *
 * @return 0 控制器已恢复运行；1 仍在恢复中；负值失败
 */
int canif_port_recover(void);

/**
 * @brief 启动 / 停止控制器
 *
 * @param start 非 0 启动，0 停止
 */
int canif_port_set_controller(int start);

/**
 * @brief 互斥锁，保护发送确认队列与控制器状态
 */
void canif_port_lock(void);
void canif_port_unlock(void);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
