/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stddef.h>

#include "os/os_mutex.h"

/*
 * 裸机没有任务并发：mutex 只校验对象状态并立即返回成功，不提供阻塞、调度
 * 公平性或优先级继承语义。与 ISR 共享的数据必须使用 os_critical。
 */

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/
static uint8_t g_baremetal_mutex_token;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  创建互斥锁
 * @param  mutex 调用方提供的互斥锁对象，创建前需清零
 * @return EF_OK 成功；EF_ERR_INVALID_ARG mutex 为 NULL；EF_ERR_ALREADY_INIT 已创建
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 */
ef_err_t os_mutex_create(os_mutex_t *mutex)
{
    /* 空对象无法记录创建状态。 */
    if (mutex == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    /* 已创建对象不重复初始化。 */
    if (mutex->handle != NULL)
    {
        return EF_ERR_ALREADY_INIT;
    }

    mutex->handle = (void *)&g_baremetal_mutex_token;
    return EF_OK;
}

/**
 * @brief  获取互斥锁
 * @param  mutex 已创建的互斥锁对象
 * @param  timeout_ms 等待时间；裸机实现不使用该值
 * @return EF_OK 成功；EF_ERR_INVALID_ARG mutex 为 NULL；EF_ERR_NOT_INIT 尚未创建
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 * @note   裸机没有任务竞争，直接返回成功，不执行等待。
 */
ef_err_t os_mutex_lock(os_mutex_t *mutex, uint32_t timeout_ms)
{
    (void)timeout_ms;

    /* 空对象或尚未创建的对象都不允许访问。 */
    if (mutex == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    if (mutex->handle == NULL)
    {
        return EF_ERR_NOT_INIT;
    }

    return EF_OK;
}

/**
 * @brief  释放互斥锁
 * @param  mutex 已创建的互斥锁对象
 * @return EF_OK 成功；EF_ERR_INVALID_ARG mutex 为 NULL；EF_ERR_NOT_INIT 尚未创建
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 */
ef_err_t os_mutex_unlock(os_mutex_t *mutex)
{
    /* 空对象或尚未创建的对象都不允许访问。 */
    if (mutex == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    if (mutex->handle == NULL)
    {
        return EF_ERR_NOT_INIT;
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
    /* 空对象或尚未创建的对象都不允许访问。 */
    if (mutex == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    if (mutex->handle == NULL)
    {
        return EF_ERR_NOT_INIT;
    }

    mutex->handle = NULL;
    return EF_OK;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
