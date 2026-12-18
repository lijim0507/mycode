/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdbool.h>
#include <stddef.h>

#include "os/os_critical.h"
#include "os/os_sem.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/
/* 裸机信号量使用静态池，不依赖动态内存；可在编译选项中覆盖池大小。 */
#ifndef OS_BAREMETAL_SEM_POOL_SIZE
#define OS_BAREMETAL_SEM_POOL_SIZE 8U
#endif

#define OS_BAREMETAL_SEM_MAGIC 0x53454D55U

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/
typedef struct
{
    uint32_t magic;
    uint32_t count;
    uint32_t max_count;
    uint8_t  in_use;
} os_baremetal_sem_slot_t;

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/
static os_baremetal_sem_slot_t *os_baremetal_sem_slot(os_sem_t *sem);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/
static os_baremetal_sem_slot_t g_sem_pool[OS_BAREMETAL_SEM_POOL_SIZE];

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  创建信号量
 * @param  sem 调用方提供的信号量对象，创建前需清零
 * @param  initial_count 初始计数，范围为 0 到 max_count
 * @param  max_count 最大计数；必须大于 0
 * @return EF_OK 成功；EF_ERR_INVALID_ARG sem 为 NULL 或计数范围无效；
 *         EF_ERR_ALREADY_INIT 已创建；EF_ERR_NO_RESOURCE 静态池已满
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 */
ef_err_t os_sem_create(os_sem_t *sem, uint32_t initial_count, uint32_t max_count)
{
    os_critical_state_t state;
    os_baremetal_sem_slot_t *slot = NULL;
    uint32_t i;

    /* 空对象无法承载信号量状态。 */
    if (sem == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    /* 已存在的信号量对象不覆盖。 */
    if (sem->handle != NULL)
    {
        return EF_ERR_ALREADY_INIT;
    }

    /* 最大计数为 0 或初始计数超过上限都无法创建。 */
    if ((max_count == 0U) || (initial_count > max_count))
    {
        return EF_ERR_INVALID_ARG;
    }

    state = os_critical_enter();
    /* 在静态池中查找第一个空闲槽位。 */
    for (i = 0U; i < OS_BAREMETAL_SEM_POOL_SIZE; i++)
    {
        if (g_sem_pool[i].in_use == 0U)
        {
            slot = &g_sem_pool[i];
            break;
        }
    }

    /* 找到槽位后初始化计数和上限。 */
    if (slot != NULL)
    {
        slot->magic = OS_BAREMETAL_SEM_MAGIC;
        slot->count = initial_count;
        slot->max_count = max_count;
        slot->in_use = 1U;
    }
    os_critical_exit(state);

    /* 静态池已满时返回资源不足。 */
    if (slot == NULL)
    {
        return EF_ERR_NO_RESOURCE;
    }

    sem->handle = (void *)slot;
    return EF_OK;
}

/**
 * @brief  获取信号量
 * @param  sem 已创建的信号量对象
 * @param  timeout_ms 等待时间；裸机实现不使用该值
 * @return EF_OK 成功；EF_ERR_INVALID_ARG sem 为 NULL；EF_ERR_NOT_INIT 尚未创建或句柄无效；
 *         EF_ERR_TIMEOUT 当前计数为 0
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 * @note   裸机没有任务调度，不能阻塞等待；计数为 0 时立即返回超时。
 */
ef_err_t os_sem_take(os_sem_t *sem, uint32_t timeout_ms)
{
    os_critical_state_t state;
    os_baremetal_sem_slot_t *slot;
    ef_err_t ret;

    (void)timeout_ms;

    /* 空对象不能访问。 */
    if (sem == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    slot = os_baremetal_sem_slot(sem);
    /* 句柄为空或不再指向有效槽位时视为未初始化。 */
    if (slot == NULL)
    {
        return EF_ERR_NOT_INIT;
    }

    state = os_critical_enter();
    /* 有计数时消耗一个；没有计数时立即返回超时。 */
    if (slot->count > 0U)
    {
        slot->count--;
        ret = EF_OK;
    }
    else
    {
        ret = EF_ERR_TIMEOUT;
    }
    os_critical_exit(state);
    return ret;
}

/**
 * @brief  释放信号量
 * @param  sem 已创建的信号量对象
 * @return EF_OK 成功；EF_ERR_INVALID_ARG sem 为 NULL；EF_ERR_NOT_INIT 尚未创建或句柄无效；
 *         EF_ERR_STATE 计数已达上限
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 */
ef_err_t os_sem_give(os_sem_t *sem)
{
    os_critical_state_t state;
    os_baremetal_sem_slot_t *slot;
    ef_err_t ret;

    /* 空对象不能访问。 */
    if (sem == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    slot = os_baremetal_sem_slot(sem);
    /* 句柄为空或不再指向有效槽位时视为未初始化。 */
    if (slot == NULL)
    {
        return EF_ERR_NOT_INIT;
    }

    state = os_critical_enter();
    /* 计数未达上限时加一；已满时返回状态错误。 */
    if (slot->count < slot->max_count)
    {
        slot->count++;
        ret = EF_OK;
    }
    else
    {
        ret = EF_ERR_STATE;
    }
    os_critical_exit(state);
    return ret;
}

/**
 * @brief  从 ISR 释放信号量
 * @param  sem 已创建的信号量对象
 * @param  higher_priority_task_woken 输出参数，不能为 NULL；裸机实现始终写入 false
 * @return EF_OK 成功；EF_ERR_INVALID_ARG sem 或 higher_priority_task_woken 为 NULL；
 *         EF_ERR_NOT_INIT 尚未创建或句柄无效；EF_ERR_STATE 计数已达上限
 * @note   调用上下文：ISR；任务 / 主循环不得调用。
 * @note   裸机没有任务调度，该接口只更新计数，不触发任务切换。
 */
ef_err_t os_sem_give_from_isr(os_sem_t *sem, bool *higher_priority_task_woken)
{
    os_critical_state_t state;
    os_baremetal_sem_slot_t *slot;
    ef_err_t ret;

    /* 目标对象和唤醒标志都必须可写。 */
    if ((sem == NULL) || (higher_priority_task_woken == NULL))
    {
        return EF_ERR_INVALID_ARG;
    }

    *higher_priority_task_woken = false;

    slot = os_baremetal_sem_slot(sem);
    /* 句柄为空或不再指向有效槽位时视为未初始化。 */
    if (slot == NULL)
    {
        return EF_ERR_NOT_INIT;
    }

    state = os_critical_enter_from_isr();
    /* 计数未达上限时加一；已满时返回状态错误。 */
    if (slot->count < slot->max_count)
    {
        slot->count++;
        ret = EF_OK;
    }
    else
    {
        ret = EF_ERR_STATE;
    }
    os_critical_exit_from_isr(state);
    return ret;
}

/**
 * @brief  删除信号量
 * @param  sem 待删除的信号量对象
 * @return EF_OK 成功；EF_ERR_INVALID_ARG sem 为 NULL；EF_ERR_NOT_INIT 尚未创建或句柄无效
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 */
ef_err_t os_sem_delete(os_sem_t *sem)
{
    os_critical_state_t state;
    os_baremetal_sem_slot_t *slot;

    /* 空对象不能访问。 */
    if (sem == NULL)
    {
        return EF_ERR_INVALID_ARG;
    }

    slot = os_baremetal_sem_slot(sem);
    /* 句柄为空或不再指向有效槽位时视为未初始化。 */
    if (slot == NULL)
    {
        return EF_ERR_NOT_INIT;
    }

    state = os_critical_enter();
    slot->magic = 0U;
    slot->count = 0U;
    slot->max_count = 0U;
    slot->in_use = 0U;
    os_critical_exit(state);

    /* 删除后清空句柄，避免悬空指针并允许重新创建。 */
    sem->handle = NULL;
    return EF_OK;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief  从公开信号量对象取得内部槽位
 * @param  sem 信号量对象
 * @return 内部槽位指针；对象无效时返回 NULL
 * @note   调用方必须先确认 sem 不为 NULL；句柄必须来自 os_sem_create。
 */
static os_baremetal_sem_slot_t *os_baremetal_sem_slot(os_sem_t *sem)
{
    os_baremetal_sem_slot_t *slot;

    /* 句柄为空表示尚未创建。 */
    if (sem->handle == NULL)
    {
        return NULL;
    }

    slot = (os_baremetal_sem_slot_t *)sem->handle;
    /* magic 或 in_use 不匹配说明对象已删除或不属于本实现。 */
    if ((slot->magic != OS_BAREMETAL_SEM_MAGIC) || (slot->in_use == 0U))
    {
        return NULL;
    }

    return slot;
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
