/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "fault_log_port.h"

#include <stdbool.h>
#include <stddef.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "esp_system.h"
#include "esp_timer.h"
#include "nvs.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* NVS 命名空间和键名，分区由应用的分区表决定 */
#ifndef FAULT_LOG_ESP32_NVS_NAMESPACE
#define FAULT_LOG_ESP32_NVS_NAMESPACE   "fault_log"
#endif

#ifndef FAULT_LOG_ESP32_NVS_KEY
#define FAULT_LOG_ESP32_NVS_KEY         "image"
#endif

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief  ESP32 平台存储上下文
 */
typedef struct
{
    nvs_handle_t      handle;   /* NVS 句柄 */
    bool              opened;   /* 句柄是否已打开 */
    SemaphoreHandle_t mutex;    /* 保护 core RAM 状态的互斥量 */
} fault_log_esp32_ctx_t;

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/
static int      esp32_fault_log_init(void);
static int      esp32_fault_log_deinit(void);
static int      esp32_fault_log_load(uint8_t *buf, uint32_t buf_size,
                                     uint32_t *out_len);
static int      esp32_fault_log_save(const uint8_t *buf, uint32_t len);
static uint32_t esp32_fault_log_uptime_ms(void);
static uint8_t  esp32_fault_log_reset_reason(void);
static void     esp32_fault_log_lock(void);
static void     esp32_fault_log_unlock(void);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

static fault_log_esp32_ctx_t g_fault_log_ctx;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  获取 ESP32 平台驱动实例
 *
 * @return 指向静态 const fault_log_port_driver_t 的指针
 */
const fault_log_port_driver_t *fault_log_port_get_driver(void)
{
    static const fault_log_port_driver_t driver =
    {
        .init             = esp32_fault_log_init,
        .deinit           = esp32_fault_log_deinit,
        .load             = esp32_fault_log_load,
        .save             = esp32_fault_log_save,
        .get_uptime_ms    = esp32_fault_log_uptime_ms,
        .get_reset_reason = esp32_fault_log_reset_reason,
        .lock             = esp32_fault_log_lock,
        .unlock           = esp32_fault_log_unlock,
    };

    return &driver;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief  创建互斥量并打开 NVS 命名空间
 *
 * @return 0: 成功, -1: 互斥量创建失败, -2: NVS 打开失败
 * @note   要求应用先完成 nvs_flash_init()
 */
static int esp32_fault_log_init(void)
{
    esp_err_t err;

    if (g_fault_log_ctx.opened)
    {
        return 0;
    }

    if (g_fault_log_ctx.mutex == NULL)
    {
        g_fault_log_ctx.mutex = xSemaphoreCreateMutex();
        if (g_fault_log_ctx.mutex == NULL)
        {
            return -1;
        }
    }

    err = nvs_open(FAULT_LOG_ESP32_NVS_NAMESPACE, NVS_READWRITE,
                   &g_fault_log_ctx.handle);
    if (err != ESP_OK)
    {
        return -2;
    }

    g_fault_log_ctx.opened = true;

    return 0;
}

/**
 * @brief  关闭 NVS 命名空间并释放互斥量
 *
 * @return 0: 成功
 */
static int esp32_fault_log_deinit(void)
{
    if (g_fault_log_ctx.opened)
    {
        nvs_close(g_fault_log_ctx.handle);
        g_fault_log_ctx.opened = false;
    }

    if (g_fault_log_ctx.mutex != NULL)
    {
        vSemaphoreDelete(g_fault_log_ctx.mutex);
        g_fault_log_ctx.mutex = NULL;
    }

    return 0;
}

/**
 * @brief  从 NVS 读取整块镜像
 *
 * @param  buf      输出缓冲区
 * @param  buf_size 缓冲区容量
 * @param  out_len  实际长度
 * @return 0: 成功, 1: 没有已保存的镜像, 2: 镜像超出缓冲区, -1: 读取失败
 */
static int esp32_fault_log_load(uint8_t *buf, uint32_t buf_size,
                                uint32_t *out_len)
{
    size_t    len = 0U;
    esp_err_t err;

    if (!g_fault_log_ctx.opened || buf == NULL || out_len == NULL)
    {
        return -1;
    }

    err = nvs_get_blob(g_fault_log_ctx.handle, FAULT_LOG_ESP32_NVS_KEY,
                       NULL, &len);
    if (err == ESP_ERR_NVS_NOT_FOUND)
    {
        return 1;
    }

    if (err != ESP_OK || len == 0U)
    {
        return -1;
    }

    if (len > (size_t)buf_size)
    {
        return 2;
    }

    err = nvs_get_blob(g_fault_log_ctx.handle, FAULT_LOG_ESP32_NVS_KEY,
                       buf, &len);
    if (err != ESP_OK)
    {
        return -1;
    }

    *out_len = (uint32_t)len;

    return 0;
}

/**
 * @brief  覆盖写入整块镜像
 *
 * nvs_set_blob 后紧跟 nvs_commit，保证一次写入要么完整生效要么保持旧值。
 *
 * @param  buf  镜像数据
 * @param  len  镜像长度
 * @return 0: 成功, -1: 写入或提交失败
 */
static int esp32_fault_log_save(const uint8_t *buf, uint32_t len)
{
    esp_err_t err;

    if (!g_fault_log_ctx.opened || buf == NULL || len == 0U)
    {
        return -1;
    }

    err = nvs_set_blob(g_fault_log_ctx.handle, FAULT_LOG_ESP32_NVS_KEY,
                       buf, len);
    if (err != ESP_OK)
    {
        return -1;
    }

    err = nvs_commit(g_fault_log_ctx.handle);
    if (err != ESP_OK)
    {
        return -1;
    }

    return 0;
}

/**
 * @brief  读取本次开机内的运行时长
 *
 * @return 毫秒数，按 32 位回绕
 */
static uint32_t esp32_fault_log_uptime_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000LL);
}

/**
 * @brief  读取平台复位原因
 *
 * @return esp_reset_reason() 的数值
 */
static uint8_t esp32_fault_log_reset_reason(void)
{
    return (uint8_t)esp_reset_reason();
}

/**
 * @brief  获取 RAM 状态互斥量
 *
 * core 只在这里做短小的 RAM 更新，不调用阻塞接口。
 */
static void esp32_fault_log_lock(void)
{
    if (g_fault_log_ctx.mutex != NULL)
    {
        (void)xSemaphoreTake(g_fault_log_ctx.mutex, portMAX_DELAY);
    }
}

/**
 * @brief  释放临界区
 */
static void esp32_fault_log_unlock(void)
{
    if (g_fault_log_ctx.mutex != NULL)
    {
        (void)xSemaphoreGive(g_fault_log_ctx.mutex);
    }
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
