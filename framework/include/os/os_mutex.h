#ifndef __OS_MUTEX_H_
#define __OS_MUTEX_H_

/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>

#include "ef_error.h"
#include "os_common.h"

/*
 * 互斥锁只用于任务 / 主循环之间的互斥。没有任务并发的实现可以退化为不阻塞返回，
 * 调用方不得依赖阻塞、调度公平性或优先级继承语义；与 ISR 共享的数据使用 os_critical。
 */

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
 * @brief  互斥锁对象
 * @note   使用前需清零（例如使用 `{0}` 初始化）；创建后不得复制对象或修改 handle。
 * @note   对象由调用方保存，句柄指向的内核对象由 OS 实现管理。
 */
typedef struct
{
    void *handle;
} os_mutex_t;

/****************************************************************************/
/*                          Exported Variables                              */
/****************************************************************************/

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  创建互斥锁
 * @param  mutex 调用方提供的互斥锁对象，创建前需清零
 * @return EF_OK 成功；EF_ERR_INVALID_ARG mutex 为 NULL；EF_ERR_ALREADY_INIT 已创建；
 *         EF_ERR_NO_RESOURCE 创建失败
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 * @note   创建可能分配内核对象；删除必须与创建配对。
 */
ef_err_t os_mutex_create(os_mutex_t *mutex);

/**
 * @brief  获取互斥锁
 * @param  mutex 已创建的互斥锁对象
 * @param  timeout_ms 等待时间；OS_NO_WAIT 立即返回，OS_WAIT_FOREVER 无限等待，其余为毫秒数
 * @return EF_OK 成功；EF_ERR_INVALID_ARG mutex 为 NULL；EF_ERR_NOT_INIT 尚未创建；
 *         EF_ERR_TIMEOUT 超时或当前无法获取
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 * @note   本接口不承诺可重入，禁止同一上下文重复加锁；不得用互斥锁保护与 ISR 共享的数据。
 */
ef_err_t os_mutex_lock(os_mutex_t *mutex, uint32_t timeout_ms);

/**
 * @brief  释放互斥锁
 * @param  mutex 当前上下文持有的互斥锁对象
 * @return EF_OK 成功；EF_ERR_INVALID_ARG mutex 为 NULL；EF_ERR_NOT_INIT 尚未创建；
 *         EF_ERR_STATE 释放失败
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 * @note   调用方必须保证由持有锁的上下文释放；不持有锁时结果未定义。
 */
ef_err_t os_mutex_unlock(os_mutex_t *mutex);

/**
 * @brief  删除互斥锁
 * @param  mutex 待删除的互斥锁对象
 * @return EF_OK 成功；EF_ERR_INVALID_ARG mutex 为 NULL；EF_ERR_NOT_INIT 尚未创建
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 * @note   删除前必须确保没有上下文持有或等待该锁；删除后 handle 置为 NULL，可重新创建。
 */
ef_err_t os_mutex_delete(os_mutex_t *mutex);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
