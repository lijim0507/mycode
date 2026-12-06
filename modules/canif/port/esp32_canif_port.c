/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "driver/twai.h"

#include "canif_port.h"

/*
 * ESP32 TWAI port：
 * - 引脚和时序由本文件顶部宏配置
 * - 提供统一 canif_port_ops_t，供 CanIf core 调用
 * - bus-off 状态通过 get_status 轮询，不使用 TWAI alert
 */

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* 可在编译选项中覆盖的 TWAI 硬件参数 */
#ifndef CANIF_TWAI_TX_GPIO
#define CANIF_TWAI_TX_GPIO    GPIO_NUM_21
#endif

#ifndef CANIF_TWAI_RX_GPIO
#define CANIF_TWAI_RX_GPIO    GPIO_NUM_22
#endif

#ifndef CANIF_TWAI_TIMING
#define CANIF_TWAI_TIMING     TWAI_TIMING_CONFIG_500KBITS() /* 默认 500 kbps */
#endif

/* TWAI 工作模式：默认 NORMAL；单板自测可覆盖为 TWAI_MODE_NO_ACK */
#ifndef CANIF_TWAI_MODE
#define CANIF_TWAI_MODE       TWAI_MODE_NORMAL
#endif

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                         Prototypes Of Local Functions                    */
/****************************************************************************/

static int esp32_canif_init(void *ctx);
static int esp32_canif_deinit(void *ctx);
static int esp32_canif_send(void *ctx, const canif_port_frame_t *frame, uint32_t timeout_ms);
static int esp32_canif_receive(void *ctx, canif_port_frame_t *frame, uint32_t timeout_ms);
static int esp32_canif_set_filter(void *ctx, const canif_port_filter_t *filter);
static int esp32_canif_get_status(void *ctx, canif_port_status_t *status);
static int esp32_canif_recover(void *ctx, uint32_t timeout_ms);
static int esp32_canif_set_controller(void *ctx, int start);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

static SemaphoreHandle_t g_canif_lock;
static uint8_t g_canif_initialized;

static const canif_port_ops_t g_esp32_canif_ops = {
    .init = esp32_canif_init,
    .deinit = esp32_canif_deinit,
    .send = esp32_canif_send,
    .receive = esp32_canif_receive,
    .set_filter = esp32_canif_set_filter,
    .get_status = esp32_canif_get_status,
    .recover = esp32_canif_recover,
    .set_controller = esp32_canif_set_controller,
};

static const canif_port_t g_esp32_canif_port = {
    .ops = &g_esp32_canif_ops,
    .ctx = NULL,
};

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 获取平台默认 CAN 控制器实例
 *
 * @return CAN 控制器实例指针
 */
const canif_port_t *canif_port_get_driver(void)
{
    return &g_esp32_canif_port;
}

/**
 * @brief 获取单调毫秒时钟
 *
 * @return 毫秒计数
 */
uint32_t canif_port_get_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

/**
 * @brief 延时指定毫秒
 *
 * @param ms 延时时间，单位毫秒
 */
void canif_port_delay(uint32_t ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms));
}

/**
 * @brief 初始化 CanIf 互斥锁
 *
 * @return 0 成功；-1 互斥锁创建失败
 */
int canif_port_lock_init(void)
{
    if (g_canif_lock == NULL)
    {
        g_canif_lock = xSemaphoreCreateMutex();
    }

    return (g_canif_lock != NULL) ? 0 : -1;
}

/**
 * @brief 获取 CanIf 互斥锁
 */
void canif_port_lock(void)
{
    if (g_canif_lock != NULL)
    {
        (void)xSemaphoreTake(g_canif_lock, portMAX_DELAY);
    }
}

/**
 * @brief 释放 CanIf 互斥锁
 */
void canif_port_unlock(void)
{
    if (g_canif_lock != NULL)
    {
        (void)xSemaphoreGive(g_canif_lock);
    }
}

/**
 * @brief 创建 CanIf 后台任务
 *
 * @param task 任务入口
 * @param arg 任务参数
 * @param name 任务名称
 * @param stack_depth 栈大小，单位字节
 * @param priority 任务优先级
 * @return 0 成功；-1 任务创建失败
 */
int canif_port_task_create(void (*task)(void *), void *arg,
                           const char *name,
                           uint32_t stack_depth, uint32_t priority)
{
    if (xTaskCreate(task, name, stack_depth, arg, priority, NULL) != pdPASS)
    {
        return -1;
    }

    return 0;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief 初始化 TWAI 外设
 *
 * @param ctx 平台上下文，当前未使用
 * @note 引脚和时序由文件顶部宏配置，不从外部传入。
 * @note 不使用 TWAI alert，bus-off 状态由 get_status 轮询。
 * @return CANIF_PORT_OK 成功；CANIF_PORT_ERR 驱动已占用或初始化失败
 */
static int esp32_canif_init(void *ctx)
{
    twai_general_config_t general_config = {
        .mode = CANIF_TWAI_MODE,
        .tx_io = CANIF_TWAI_TX_GPIO,
        .rx_io = CANIF_TWAI_RX_GPIO,
        .clkout_io = GPIO_NUM_NC,
        .bus_off_io = GPIO_NUM_NC,
        .tx_queue_len = 16,
        .rx_queue_len = 16,
        .alerts_enabled = 0,
        .clkout_divider = 0,
    };
    twai_timing_config_t timing_config = CANIF_TWAI_TIMING;
    twai_filter_config_t filter_config = TWAI_FILTER_CONFIG_ACCEPT_ALL();

    (void)ctx;

    /* 同一 TWAI 控制器只允许一个 CanIf 实例持有 */
    if (g_canif_initialized)
    {
        return CANIF_PORT_ERR;
    }

    /* 驱动安装失败 */
    if (twai_driver_install(&general_config, &timing_config, &filter_config) != ESP_OK)
    {
        return CANIF_PORT_ERR;
    }

    /* 启动失败时回滚驱动安装 */
    if (twai_start() != ESP_OK)
    {
        (void)twai_driver_uninstall();
        return CANIF_PORT_ERR;
    }

    g_canif_initialized = 1;

    return CANIF_PORT_OK;
}

/**
 * @brief 释放 TWAI 外设
 *
 * @param ctx 平台上下文，当前未使用
 * @return CANIF_PORT_OK 成功
 */
static int esp32_canif_deinit(void *ctx)
{
    (void)ctx;

    if (!g_canif_initialized)
    {
        return CANIF_PORT_OK;
    }

    (void)twai_stop();
    (void)twai_driver_uninstall();
    g_canif_initialized = 0;

    return CANIF_PORT_OK;
}

/**
 * @brief 发送一帧 CAN 数据
 *
 * @param ctx 平台上下文，当前未使用
 * @param frame CAN 帧指针
 * @param timeout_ms 发送超时，单位毫秒
 * @return CANIF_PORT_OK 已写入 TWAI 发送队列；CANIF_PORT_BUSY 发送队列忙；
 *         CANIF_PORT_ERR 参数或驱动错误；CANIF_PORT_UNSUPPORTED 不支持 CAN FD
 */
static int esp32_canif_send(void *ctx, const canif_port_frame_t *frame, uint32_t timeout_ms)
{
    twai_message_t message;
    TickType_t ticks;
    esp_err_t ret;

    (void)ctx;

    /* TWAI 经典帧最多 8 字节 */
    if (frame == NULL || frame->dlc > 8)
    {
        return CANIF_PORT_ERR;
    }

    /* 经典 TWAI 不支持 CAN FD */
    if ((frame->flags & CANIF_PORT_FLAG_FD) != 0)
    {
        return CANIF_PORT_UNSUPPORTED;
    }

    (void)memset(&message, 0, sizeof(message));
    message.identifier = frame->id;
    message.extd = (frame->id_type == CANIF_PORT_ID_EXTENDED) ? 1 : 0;
    message.rtr = (frame->frame_type == CANIF_PORT_FRAME_REMOTE) ? 1 : 0;
    message.data_length_code = frame->dlc;

    if (frame->dlc > 0)
    {
        (void)memcpy(message.data, frame->data, frame->dlc);
    }

    ticks = (timeout_ms == UINT32_MAX) ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);

    ret = twai_transmit(&message, ticks);
    if (ret == ESP_OK)
    {
        return CANIF_PORT_OK;
    }

    if (ret == ESP_ERR_TIMEOUT)
    {
        return CANIF_PORT_BUSY;
    }

    return CANIF_PORT_ERR;
}

/**
 * @brief 接收一帧 CAN 数据
 *
 * @param ctx 平台上下文，当前未使用
 * @param frame 接收帧输出指针
 * @param timeout_ms 接收超时，单位毫秒
 * @return 1 收到帧；0 超时；CANIF_PORT_ERR 参数或驱动错误
 */
static int esp32_canif_receive(void *ctx, canif_port_frame_t *frame, uint32_t timeout_ms)
{
    twai_message_t message;
    TickType_t ticks;
    esp_err_t ret;

    (void)ctx;

    if (frame == NULL)
    {
        return CANIF_PORT_ERR;
    }

    ticks = (timeout_ms == UINT32_MAX) ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);

    ret = twai_receive(&message, ticks);
    if (ret == ESP_ERR_TIMEOUT)
    {
        return 0;
    }

    if (ret != ESP_OK)
    {
        return CANIF_PORT_ERR;
    }

    (void)memset(frame, 0, sizeof(*frame));
    frame->id = message.identifier;
    frame->id_type = (message.extd != 0) ? CANIF_PORT_ID_EXTENDED : CANIF_PORT_ID_STANDARD;
    frame->frame_type = (message.rtr != 0) ? CANIF_PORT_FRAME_REMOTE : CANIF_PORT_FRAME_DATA;
    frame->dlc = message.data_length_code;

    if (frame->dlc > CANIF_PORT_MAX_DLC)
    {
        frame->dlc = CANIF_PORT_MAX_DLC;
    }

    if (frame->dlc > 0)
    {
        (void)memcpy(frame->data, message.data, frame->dlc);
    }

    return 1;
}

/**
 * @brief 设置硬件接收过滤器
 *
 * @param ctx 平台上下文，当前未使用
 * @param filter 过滤器指针
 * @return CANIF_PORT_UNSUPPORTED
 */
static int esp32_canif_set_filter(void *ctx, const canif_port_filter_t *filter)
{
    (void)ctx;
    (void)filter;

    return CANIF_PORT_UNSUPPORTED;
}

/**
 * @brief 读取 TWAI 控制器状态
 *
 * @param ctx 平台上下文，当前未使用
 * @param status 状态输出指针
 * @return CANIF_PORT_OK 成功；CANIF_PORT_ERR 状态读取失败
 */
static int esp32_canif_get_status(void *ctx, canif_port_status_t *status)
{
    twai_status_info_t info;

    (void)ctx;

    if (status == NULL)
    {
        return CANIF_PORT_ERR;
    }

    if (twai_get_status_info(&info) != ESP_OK)
    {
        return CANIF_PORT_ERR;
    }

    (void)memset(status, 0, sizeof(*status));

    /* TWAI 状态映射到 CanIf port 状态 */
    switch (info.state)
    {
    case TWAI_STATE_RUNNING:
        status->state = CANIF_PORT_STATE_STARTED;
        break;
    case TWAI_STATE_BUS_OFF:
    case TWAI_STATE_RECOVERING:
        status->state = CANIF_PORT_STATE_BUS_OFF;
        break;
    case TWAI_STATE_STOPPED:
    default:
        status->state = CANIF_PORT_STATE_STOPPED;
        break;
    }

    status->tx_error_count = (uint8_t)info.tx_error_counter;
    status->rx_error_count = (uint8_t)info.rx_error_counter;

    return CANIF_PORT_OK;
}

/**
 * @brief 推进 TWAI bus-off 恢复
 *
 * @param ctx 平台上下文，当前未使用
 * @param timeout_ms 恢复超时，单位毫秒
 * @return CANIF_PORT_OK 已恢复；1 恢复中；CANIF_PORT_ERR 状态读取或恢复失败
 */
static int esp32_canif_recover(void *ctx, uint32_t timeout_ms)
{
    twai_status_info_t info;

    (void)ctx;
    (void)timeout_ms;

    if (twai_get_status_info(&info) != ESP_OK)
    {
        return CANIF_PORT_ERR;
    }

    /* 状态机：BUS_OFF 启动恢复，RECOVERING 等待，STOPPED 重新启动 */
    if (info.state == TWAI_STATE_BUS_OFF)
    {
        if (twai_initiate_recovery() != ESP_OK)
        {
            return CANIF_PORT_ERR;
        }

        return 1;
    }

    if (info.state == TWAI_STATE_RECOVERING)
    {
        return 1;
    }

    if (info.state == TWAI_STATE_STOPPED)
    {
        return (twai_start() == ESP_OK) ? CANIF_PORT_OK : CANIF_PORT_ERR;
    }

    return CANIF_PORT_OK;
}

/**
 * @brief 启动或停止 TWAI 控制器
 *
 * @param ctx 平台上下文，当前未使用
 * @param start 非 0 启动，0 停止
 * @return CANIF_PORT_OK 成功；CANIF_PORT_ERR 启动或停止失败
 */
static int esp32_canif_set_controller(void *ctx, int start)
{
    (void)ctx;

    /* start 非 0 启动，0 停止 */
    if (start)
    {
        return (twai_start() == ESP_OK) ? CANIF_PORT_OK : CANIF_PORT_ERR;
    }

    return (twai_stop() == ESP_OK) ? CANIF_PORT_OK : CANIF_PORT_ERR;
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
