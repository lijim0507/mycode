#ifndef __OS_SEM_H_
#define __OS_SEM_H_

/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdbool.h>
#include <stdint.h>

#include "ef_error.h"
#include "os_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief  信号量对象
 * @note   使用前需清零（例如使用 `{0}` 初始化）；创建后不得复制对象或修改 handle。
 * @note   二值信号量使用 max_count = 1 的信号量。
 */
typedef struct
{
    void *handle;
} os_sem_t;

/****************************************************************************/
/*                          Exported Variables                              */
/****************************************************************************/

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  创建信号量
 * @param  sem 调用方提供的信号量对象，创建前需清零
 * @param  initial_count 初始计数，范围为 0 到 max_count
 * @param  max_count 最大计数；必须大于 0
 * @return EF_OK 成功；EF_ERR_INVALID_ARG sem 为 NULL 或计数范围无效；
 *         EF_ERR_ALREADY_INIT 已创建；EF_ERR_NO_RESOURCE 创建失败
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 * @note   创建可能分配内核对象；删除必须与创建配对。
 */
ef_err_t os_sem_create(os_sem_t *sem, uint32_t initial_count, uint32_t max_count);

/**
 * @brief  获取信号量
 * @param  sem 已创建的信号量对象
 * @param  timeout_ms 等待时间；OS_NO_WAIT 立即返回，OS_WAIT_FOREVER 无限等待，其余为毫秒数
 * @return EF_OK 成功；EF_ERR_INVALID_ARG sem 为 NULL；EF_ERR_NOT_INIT 尚未创建；
 *         EF_ERR_TIMEOUT 超时或当前无法获取
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 * @note   不支持阻塞等待的运行环境不得伪造等待；信号量不可用时应立即返回 EF_ERR_TIMEOUT。
 */
ef_err_t os_sem_take(os_sem_t *sem, uint32_t timeout_ms);

/**
 * @brief  释放信号量
 * @param  sem 已创建的信号量对象
 * @return EF_OK 成功；EF_ERR_INVALID_ARG sem 为 NULL；EF_ERR_NOT_INIT 尚未创建；
 *         EF_ERR_STATE 计数已达上限
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 */
ef_err_t os_sem_give(os_sem_t *sem);

/**
 * @brief  从 ISR 释放信号量
 * @param  sem 已创建的信号量对象
 * @param  higher_priority_task_woken 输出参数，不能为 NULL；成功时写入是否唤醒了更高优先级任务
 * @return EF_OK 成功；EF_ERR_INVALID_ARG sem 或 higher_priority_task_woken 为 NULL；
 *         EF_ERR_NOT_INIT 尚未创建；EF_ERR_STATE 计数已达上限
 * @note   调用上下文：ISR；不要在任务 / 主循环中调用。
 * @note   本接口只报告唤醒状态，不在内部执行任务切换；调用方应在 ISR 退出时调用
 *         os_yield_from_isr()，或在平台 ISR 回调中把该标志返回给调度器。
 */
ef_err_t os_sem_give_from_isr(os_sem_t *sem, bool *higher_priority_task_woken);

/**
 * @brief  删除信号量
 * @param  sem 待删除的信号量对象
 * @return EF_OK 成功；EF_ERR_INVALID_ARG sem 为 NULL；EF_ERR_NOT_INIT 尚未创建
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 * @note   删除前必须确保没有上下文等待该信号量；删除后 handle 置为 NULL，可重新创建。
 */
ef_err_t os_sem_delete(os_sem_t *sem);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
