/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stddef.h>

#include "os_freertos_headers.h"
#include "os/os_sem.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/
/* 本实现依赖 FreeRTOS 计数信号量和动态创建的内核对象。 */
#if (configUSE_COUNTING_SEMAPHORES != 1)
#error "os_sem: configUSE_COUNTING_SEMAPHORES must be 1"
#endif

#if (configSUPPORT_DYNAMIC_ALLOCATION != 1)
#error "os_sem: configSUPPORT_DYNAMIC_ALLOCATION must be 1"
#endif

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

/****************************************************************************/
/*                          Global Variables                                */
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
 */
ef_err_t os_sem_create(os_sem_t *sem, uint32_t initial_count, uint32_t max_count)
{
    SemaphoreHandle_t handle;

    /* 空对象无法承载内核句柄。 */
    if (sem == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    /* 已存在的句柄不覆盖，避免泄漏内核对象。 */
    if (sem->handle != NULL)
    {
        return EF_ERR_ALREADY_INIT;
    }

    /* 最大计数为 0 或初始计数超过上限都无法创建。 */
    if ((max_count == 0U) || (initial_count > max_count))
    {
        return EF_ERR_INVALID_ARG;
    }

    handle = xSemaphoreCreateCounting((UBaseType_t)max_count, (UBaseType_t)initial_count);
    /* 动态分配失败时保持对象未初始化。 */
    if (handle == NULL)
    {
        return EF_ERR_NO_RESOURCE;
    }

    sem->handle = (void *)handle;
    return EF_OK;
}

/**
 * @brief  获取信号量
 * @param  sem 已创建的信号量对象
 * @param  timeout_ms 等待时间；OS_NO_WAIT 立即返回，OS_WAIT_FOREVER 无限等待
 * @return EF_OK 成功；EF_ERR_INVALID_ARG sem 为 NULL；EF_ERR_NOT_INIT 尚未创建；
 *         EF_ERR_TIMEOUT 超时或当前无法获取
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 */
ef_err_t os_sem_take(os_sem_t *sem, uint32_t timeout_ms)
{
    TickType_t ticks;

    /* 空对象或尚未创建的句柄都不允许访问。 */
    if (sem == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    if (sem->handle == NULL)
    {
        return EF_ERR_NOT_INIT;
    }

    /* 无限等待映射为 portMAX_DELAY，其余毫秒值换算为 tick。 */
    ticks = (timeout_ms == OS_WAIT_FOREVER) ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);

    /* 未取得信号量（包括超时）统一返回超时错误。 */
    if (xSemaphoreTake((SemaphoreHandle_t)sem->handle, ticks) != pdTRUE)
    {
        return EF_ERR_TIMEOUT;
    }

    return EF_OK;
}

/**
 * @brief  释放信号量
 * @param  sem 已创建的信号量对象
 * @return EF_OK 成功；EF_ERR_INVALID_ARG sem 为 NULL；EF_ERR_NOT_INIT 尚未创建；
 *         EF_ERR_STATE 计数已达上限
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 */
ef_err_t os_sem_give(os_sem_t *sem)
{
    /* 空对象或尚未创建的句柄都不允许访问。 */
    if (sem == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    if (sem->handle == NULL)
    {
        return EF_ERR_NOT_INIT;
    }

    /* 计数达到上限时 FreeRTOS 返回失败。 */
    if (xSemaphoreGive((SemaphoreHandle_t)sem->handle) != pdTRUE)
    {
        return EF_ERR_STATE;
    }

    return EF_OK;
}

/**
 * @brief  从 ISR 释放信号量
 * @param  sem 已创建的信号量对象
 * @param  higher_priority_task_woken 输出参数，不能为 NULL；成功时写入是否唤醒了更高优先级任务
 * @return EF_OK 成功；EF_ERR_INVALID_ARG sem 或 higher_priority_task_woken 为 NULL；
 *         EF_ERR_NOT_INIT 尚未创建；EF_ERR_STATE 计数已达上限
 * @note   调用上下文：ISR；任务 / 主循环不得调用。
 * @note   本接口不执行任务切换；调用方应使用 os_yield_from_isr()，或在平台 ISR 回调中把
 *         higher_priority_task_woken 返回给调度器。
 */
ef_err_t OS_FREERTOS_ISR_ATTR os_sem_give_from_isr(os_sem_t *sem, bool *higher_priority_task_woken)
{
    BaseType_t task_woken = pdFALSE;

    /* 目标对象和唤醒标志都必须可写。 */
    if ((sem == NULL) || (higher_priority_task_woken == NULL))
    {
        return EF_ERR_INVALID_ARG;
    }

    *higher_priority_task_woken = false;

    /* 尚未创建的信号量不能释放。 */
    if (sem->handle == NULL)
    {
        return EF_ERR_NOT_INIT;
    }

    /* 计数达到上限时 FreeRTOS 返回失败，不触发任务切换。 */
    if (xSemaphoreGiveFromISR((SemaphoreHandle_t)sem->handle, &task_woken) != pdTRUE)
    {
        return EF_ERR_STATE;
    }

    /* 只向调用方报告唤醒状态，由调用方在 ISR 退出路径完成切换。 */
    *higher_priority_task_woken = (task_woken != pdFALSE) ? true : false;
    return EF_OK;
}

/**
 * @brief  删除信号量
 * @param  sem 待删除的信号量对象
 * @return EF_OK 成功；EF_ERR_INVALID_ARG sem 为 NULL；EF_ERR_NOT_INIT 尚未创建
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 */
ef_err_t os_sem_delete(os_sem_t *sem)
{
    /* 空对象或尚未创建的句柄都不允许访问。 */
    if (sem == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    if (sem->handle == NULL)
    {
        return EF_ERR_NOT_INIT;
    }

    vSemaphoreDelete((SemaphoreHandle_t)sem->handle);
    /* 删除后清空句柄，避免悬空指针并允许重新创建。 */
    sem->handle = NULL;
    return EF_OK;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
