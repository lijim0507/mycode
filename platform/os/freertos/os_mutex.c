/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stddef.h>

#include "os_freertos_headers.h"
#include "os/os_mutex.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/
/* 本实现依赖 FreeRTOS 互斥量和动态创建的内核对象。 */
#if (configUSE_MUTEXES != 1)
#error "os_mutex: configUSE_MUTEXES must be 1"
#endif

#if (configSUPPORT_DYNAMIC_ALLOCATION != 1)
#error "os_mutex: configSUPPORT_DYNAMIC_ALLOCATION must be 1"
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
 * @brief  创建互斥锁
 * @param  mutex 调用方提供的互斥锁对象，创建前需清零
 * @return EF_OK 成功；EF_ERR_INVALID_ARG mutex 为 NULL；EF_ERR_ALREADY_INIT 已创建；
 *         EF_ERR_NO_RESOURCE 创建失败
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 */
ef_err_t os_mutex_create(os_mutex_t *mutex)
{
    SemaphoreHandle_t handle;

    /* 空对象无法承载内核句柄。 */
    if (mutex == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    /* 已存在的句柄不覆盖，避免泄漏内核对象。 */
    if (mutex->handle != NULL)
    {
        return EF_ERR_ALREADY_INIT;
    }

    handle = xSemaphoreCreateMutex();
    /* 动态分配失败时保持对象未初始化。 */
    if (handle == NULL)
    {
        return EF_ERR_NO_RESOURCE;
    }

    mutex->handle = (void *)handle;
    return EF_OK;
}

/**
 * @brief  获取互斥锁
 * @param  mutex 已创建的互斥锁对象
 * @param  timeout_ms 等待时间；OS_NO_WAIT 立即返回，OS_WAIT_FOREVER 无限等待
 * @return EF_OK 成功；EF_ERR_INVALID_ARG mutex 为 NULL；EF_ERR_NOT_INIT 尚未创建；
 *         EF_ERR_TIMEOUT 超时或未获取到锁
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 */
ef_err_t os_mutex_lock(os_mutex_t *mutex, uint32_t timeout_ms)
{
    TickType_t ticks;

    /* 空对象或尚未创建的句柄都不允许访问。 */
    if (mutex == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    if (mutex->handle == NULL)
    {
        return EF_ERR_NOT_INIT;
    }

    /* 无限等待映射为 portMAX_DELAY，其余毫秒值换算为 tick。 */
    ticks = (timeout_ms == OS_WAIT_FOREVER) ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);

    /* 未取得锁（包括超时）统一返回超时错误。 */
    if (xSemaphoreTake((SemaphoreHandle_t)mutex->handle, ticks) != pdTRUE)
    {
        return EF_ERR_TIMEOUT;
    }

    return EF_OK;
}

/**
 * @brief  释放互斥锁
 * @param  mutex 当前上下文持有的互斥锁对象
 * @return EF_OK 成功；EF_ERR_INVALID_ARG mutex 为 NULL；EF_ERR_NOT_INIT 尚未创建；
 *         EF_ERR_STATE 释放失败
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 */
ef_err_t os_mutex_unlock(os_mutex_t *mutex)
{
    /* 空对象或尚未创建的句柄都不允许访问。 */
    if (mutex == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    if (mutex->handle == NULL)
    {
        return EF_ERR_NOT_INIT;
    }

    /* FreeRTOS 给出失败时不能忽略，交给调用方判断状态。 */
    if (xSemaphoreGive((SemaphoreHandle_t)mutex->handle) != pdTRUE)
    {
        return EF_ERR_STATE;
    }

    return EF_OK;
}

/**
 * @brief  删除互斥锁
 * @param  mutex 待删除的互斥锁对象
 * @return EF_OK 成功；EF_ERR_INVALID_ARG mutex 为 NULL；EF_ERR_NOT_INIT 尚未创建
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 */
ef_err_t os_mutex_delete(os_mutex_t *mutex)
{
    /* 空对象或尚未创建的句柄都不允许访问。 */
    if (mutex == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    if (mutex->handle == NULL)
    {
        return EF_ERR_NOT_INIT;
    }

    vSemaphoreDelete((SemaphoreHandle_t)mutex->handle);
    /* 删除后清空句柄，避免悬空指针并允许重新创建。 */
    mutex->handle = NULL;
    return EF_OK;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
