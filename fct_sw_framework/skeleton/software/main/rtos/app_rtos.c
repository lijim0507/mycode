#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "fct/app_fct.h"
#include "test/app_test.h"

#include "app_rtos.h"

/** 测试任务栈大小，单位：字 */
#define RTOS_APP_TEST_TASK_STACK_SIZE 4096U
/** 测试任务优先级 */
#define RTOS_APP_TEST_TASK_PRIORITY 3U
/** 上报任务栈大小，单位：字 */
#define RTOS_FCT_TASK_STACK_SIZE 3072U
/** 上报任务优先级，低于测试任务，周期发帧不抢测试节拍 */
#define RTOS_FCT_TASK_PRIORITY 2U

/** 本文件日志标签 */
static const char *g_tag = "app_rtos";

/** app_fct 状态与组帧缓冲的互斥锁 */
static SemaphoreHandle_t g_fct_mutex;

/**
 * @brief 创建互斥锁并启动各任务。
 */
void app_rtos_start(void)
{
    BaseType_t create_result;

    /* 两个任务都会用这把锁，先建锁再建任务 */
    g_fct_mutex = xSemaphoreCreateMutex();
    if (g_fct_mutex == NULL)
    {
        ESP_LOGE(g_tag, "create fct mutex failed");
    }

    create_result = xTaskCreate(app_test_task, "app_test", RTOS_APP_TEST_TASK_STACK_SIZE, NULL,
                                RTOS_APP_TEST_TASK_PRIORITY, NULL);
    if (create_result != pdPASS)
    {
        ESP_LOGE(g_tag, "create app test task failed: %d", (int)create_result);
    }

    create_result = xTaskCreate(app_fct_task, "app_fct", RTOS_FCT_TASK_STACK_SIZE, NULL,
                                RTOS_FCT_TASK_PRIORITY, NULL);
    if (create_result != pdPASS)
    {
        ESP_LOGE(g_tag, "create fct task failed: %d", (int)create_result);
    }
}

/**
 * @brief 获取 FCT 上报互斥锁。
 */
void app_rtos_fct_lock(void)
{
    /* 锁创建失败时降级为不加锁，上报不能把测试流程卡死 */
    if (g_fct_mutex != NULL)
    {
        (void)xSemaphoreTake(g_fct_mutex, portMAX_DELAY);
    }
}

/**
 * @brief 释放 FCT 上报互斥锁。
 */
void app_rtos_fct_unlock(void)
{
    if (g_fct_mutex != NULL)
    {
        (void)xSemaphoreGive(g_fct_mutex);
    }
}
