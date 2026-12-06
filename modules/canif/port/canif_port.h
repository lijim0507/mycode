#ifndef __CANIF_PORT_H_
#define __CANIF_PORT_H_

/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "canif_port_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                          Exported Variables                              */
/****************************************************************************/

/****************************************************************************/
/*                         Exported Functions                               */
/****************************************************************************/

/**
 * @brief 获取平台默认 CAN 控制器实例
 *
 * @note 返回静态实例；同一硬件控制器只能被一个 CanIf 实例初始化。
 *       多控制器场景请为每个控制器提供独立的 canif_port_t。
 *
 * @return CAN 控制器实例指针
 */
const canif_port_t *canif_port_get_driver(void);

/**
 * @brief 获取单调毫秒时钟
 *
 * @return 毫秒计数
 */
uint32_t canif_port_get_ms(void);

/**
 * @brief 延时指定毫秒
 *
 * @param ms 延时时间，单位毫秒
 */
void canif_port_delay(uint32_t ms);

/**
 * @brief 初始化 CanIf 互斥锁
 *
 * @note 多次调用应保持幂等。
 *
 * @return 0 成功；-1 互斥锁创建失败
 */
int canif_port_lock_init(void);

/**
 * @brief 获取 CanIf 互斥锁
 */
void canif_port_lock(void);

/**
 * @brief 释放 CanIf 互斥锁
 */
void canif_port_unlock(void);

/**
 * @brief 创建 CanIf 后台任务
 *
 * @param task 任务入口
 * @param arg 任务参数
 * @param name 任务名称
 * @param stack_depth 栈大小，单位由平台决定
 * @param priority 任务优先级
 * @note ESP-IDF 下 stack_depth 按字节计。
 * @return 0 成功；-1 任务创建失败
 */
int canif_port_task_create(void (*task)(void *), void *arg,
                           const char *name,
                           uint32_t stack_depth, uint32_t priority);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
