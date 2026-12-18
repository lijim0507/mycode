/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stddef.h>

#include "os_freertos_headers.h"
#include "os/os_task.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/
/* 本实现使用动态分配创建任务。 */
#if (configSUPPORT_DYNAMIC_ALLOCATION != 1)
#error "os_task: configSUPPORT_DYNAMIC_ALLOCATION must be 1"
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
 * @brief  创建 FreeRTOS 任务
 * @param  config 任务配置，stack_size 单位为字节
 * @return EF_OK 成功；EF_ERR_INVALID_ARG 配置无效；EF_ERR_NO_RESOURCE 创建失败
 * @note   调用上下文：任务 / 主循环；不得在 ISR 调用。
 * @note   ESP-IDF 的 xTaskCreate 栈大小按字节解释；通用 FreeRTOS 按 StackType_t 元素数解释，
 *         本实现会把字节数向上取整换算为元素数。
 */
ef_err_t os_task_create(const os_task_config_t *config)
{
    BaseType_t ret;
    configSTACK_DEPTH_TYPE stack_depth;

    /* 任务配置和必需的字段都要有效。 */
    if ((config == NULL) || (config->name == NULL) || (config->entry == NULL) ||
        (config->stack_size == 0U))
    {
        return EF_ERR_INVALID_ARG;
    }

    /* 优先级超出运行环境配置范围时直接拒绝，避免 xTaskCreate 内部断言。 */
    if (config->priority >= (uint32_t)configMAX_PRIORITIES)
    {
        return EF_ERR_INVALID_ARG;
    }

#if defined(ESP_PLATFORM)
    /* ESP-IDF 的任务栈参数按字节解释。 */
    stack_depth = (configSTACK_DEPTH_TYPE)config->stack_size;
#else
    /* 通用 FreeRTOS 的任务栈参数按 StackType_t 元素数解释，向上取整避免栈偏小。 */
    stack_depth = (configSTACK_DEPTH_TYPE)
        ((config->stack_size + sizeof(StackType_t) - 1U) / sizeof(StackType_t));
#endif

    /* 任务不保存句柄；应用层当前只需要创建和自行退出。 */
    ret = xTaskCreate(config->entry, config->name, stack_depth, config->arg,
                      (UBaseType_t)config->priority, NULL);
    if (ret != pdPASS)
    {
        return EF_ERR_NO_RESOURCE;
    }

    return EF_OK;
}

/**
 * @brief  删除当前任务
 * @return FreeRTOS 成功路径不返回；正常不会返回错误
 * @note   调用上下文：任务；不得在 ISR 调用。
 */
ef_err_t os_task_delete_current(void)
{
    vTaskDelete(NULL);
    return EF_OK;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
