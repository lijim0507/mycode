#include "esp_log.h"

#include "common/app_version.h"
#include "rtos/app_rtos.h"

/** 本文件日志标签 */
static const char *g_tag = "main";

/**
 * @brief 应用入口，打印启动信息后交给 RTOS 层创建任务
 */
void app_main(void)
{
    ESP_LOGI(g_tag, "%s started", APP_PROJECT_NAME);
    app_rtos_start();
}
