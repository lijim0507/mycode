/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "os_freertos_headers.h"
#include "os/os_critical.h"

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
#if defined(ESP_PLATFORM)
/* ESP-IDF 的 SMP FreeRTOS 任务临界区需要显式传入 spinlock。 */
static portMUX_TYPE g_os_task_critical_mux = portMUX_INITIALIZER_UNLOCKED;
#endif

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  进入任务 / 主循环临界区
 * @return 进入时保存的状态；FreeRTOS 任务临界区内部维护嵌套计数，此处返回 0
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 */
os_critical_state_t os_critical_enter(void)
{
#if defined(ESP_PLATFORM)
    taskENTER_CRITICAL(&g_os_task_critical_mux);
#else
    taskENTER_CRITICAL();
#endif
    return 0U;
}

/**
 * @brief  退出任务 / 主循环临界区
 * @param  state os_critical_enter 返回的状态
 * @note   调用上下文：任务 / 主循环；必须与同一上下文中的 enter 配对。
 */
void os_critical_exit(os_critical_state_t state)
{
    /* FreeRTOS 任务临界区依靠内部嵌套计数退出，状态值只用于接口对称。 */
    (void)state;
#if defined(ESP_PLATFORM)
    taskEXIT_CRITICAL(&g_os_task_critical_mux);
#else
    taskEXIT_CRITICAL();
#endif
}

/**
 * @brief  进入 ISR 临界区
 * @return 进入时保存的中断状态，退出时必须原样传回
 * @note   调用上下文：ISR；不得在任务 / 主循环调用。
 */
os_critical_state_t OS_FREERTOS_ISR_ATTR os_critical_enter_from_isr(void)
{
    return (os_critical_state_t)taskENTER_CRITICAL_FROM_ISR();
}

/**
 * @brief  退出 ISR 临界区
 * @param  state os_critical_enter_from_isr 返回的状态
 * @note   调用上下文：ISR；必须与同一 ISR 上下文中的 enter 配对。
 */
void OS_FREERTOS_ISR_ATTR os_critical_exit_from_isr(os_critical_state_t state)
{
    taskEXIT_CRITICAL_FROM_ISR((UBaseType_t)state);
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
