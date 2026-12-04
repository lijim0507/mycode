/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "canif_port.h"

#include <string.h>

#include "driver/twai.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

#ifndef CANIF_TWAI_TX_GPIO
#define CANIF_TWAI_TX_GPIO    GPIO_NUM_21
#endif

#ifndef CANIF_TWAI_RX_GPIO
#define CANIF_TWAI_RX_GPIO    GPIO_NUM_22
#endif

/****************************************************************************/
/*                         Global Variables                                 */
/****************************************************************************/

static SemaphoreHandle_t g_can_lock;

/****************************************************************************/
/*                         Prototypes Of Local Functions                    */
/****************************************************************************/

static int esp32_canif_init(void);
static int esp32_canif_deinit(void);
static int esp32_canif_send(uint32_t id, const uint8_t *data, uint8_t len);
static int esp32_canif_receive(uint32_t *id, uint8_t *data, uint8_t *len,
                               uint32_t timeout_ms);

/****************************************************************************/
/*                         Exported Functions                               */
/****************************************************************************/

const can_port_driver_t *canif_port_get_driver(void)
{
    static const can_port_driver_t driver = {
        .init    = esp32_canif_init,
        .deinit  = esp32_canif_deinit,
        .send    = esp32_canif_send,
        .receive = esp32_canif_receive,
    };
    return &driver;
}

uint32_t canif_port_get_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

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

uint32_t canif_port_take_events(void)
{
    uint32_t alerts = 0;
    uint32_t events = 0;
    twai_status_info_t status;

    if (twai_read_alerts(&alerts, 0) == ESP_OK)
    {
        if (alerts & TWAI_ALERT_TX_SUCCESS)
        {
            events |= CANIF_PORT_EVENT_TX_OK;
        }

        if (alerts & TWAI_ALERT_TX_FAILED)
        {
            events |= CANIF_PORT_EVENT_TX_FAIL;
        }
    }

    if (twai_get_status_info(&status) == ESP_OK && status.state == TWAI_STATE_BUS_OFF)
    {
        events |= CANIF_PORT_EVENT_BUS_OFF;
    }

    return events;
}

int canif_port_recover(void)
{
    twai_status_info_t status;

    if (twai_get_status_info(&status) != ESP_OK)
    {
        return -1;
    }

    if (status.state == TWAI_STATE_BUS_OFF)
    {
        (void)twai_initiate_recovery();
        return 1;
    }

    if (status.state == TWAI_STATE_RECOVERING)
    {
        return 1;
    }

    /* 恢复完成后控制器回到 STOPPED，需要重新启动 */
    if (status.state == TWAI_STATE_STOPPED)
    {
        return (twai_start() == ESP_OK) ? 0 : -1;
    }

    return 0;
}

int canif_port_set_controller(int start)
{
    if (start)
    {
        return (twai_start() == ESP_OK) ? 0 : -1;
    }

    return (twai_stop() == ESP_OK) ? 0 : -1;
}

void canif_port_lock(void)
{
    if (g_can_lock != NULL)
    {
        (void)xSemaphoreTake(g_can_lock, portMAX_DELAY);
    }
}

void canif_port_unlock(void)
{
    if (g_can_lock != NULL)
    {
        (void)xSemaphoreGive(g_can_lock);
    }
}

/****************************************************************************/
/*                         Static Functions                                 */
/****************************************************************************/

/**
 * @brief  初始化 TWAI 外设
 *
 * @return 0: 成功, -1: 驱动安装失败, -2: 启动失败
 */
static int esp32_canif_init(void)
{
    twai_general_config_t g_cfg = {
        .mode           = TWAI_MODE_NORMAL,
        .tx_io          = CANIF_TWAI_TX_GPIO,
        .rx_io          = CANIF_TWAI_RX_GPIO,
        .clkout_io      = GPIO_NUM_NC,
        .bus_off_io     = GPIO_NUM_NC,
        .tx_queue_len   = 16,
        .rx_queue_len   = 16,
        .alerts_enabled = TWAI_ALERT_TX_SUCCESS | TWAI_ALERT_TX_FAILED |
                          TWAI_ALERT_BUS_OFF,
        .clkout_divider = 0,
    };

    twai_timing_config_t t_cfg = TWAI_TIMING_CONFIG_500KBITS();
    twai_filter_config_t f_cfg = TWAI_FILTER_CONFIG_ACCEPT_ALL();

    if (twai_driver_install(&g_cfg, &t_cfg, &f_cfg) != ESP_OK)
    {
        return -1;
    }

    if (twai_start() != ESP_OK)
    {
        twai_driver_uninstall();
        return -2;
    }

    g_can_lock = xSemaphoreCreateMutex();
    if (g_can_lock == NULL)
    {
        twai_stop();
        twai_driver_uninstall();
        return -3;
    }

    return 0;
}

/**
 * @brief  释放 TWAI 外设资源
 *
 * @return 0: 成功
 */
static int esp32_canif_deinit(void)
{
    if (g_can_lock != NULL)
    {
        vSemaphoreDelete(g_can_lock);
        g_can_lock = NULL;
    }

    twai_stop();
    twai_driver_uninstall();
    return 0;
}

/**
 * @brief  发送 CAN 帧
 *
 * @return 0: 成功, -1: 发送失败
 */
static int esp32_canif_send(uint32_t id, const uint8_t *data, uint8_t len)
{
    twai_message_t tx_msg;

    (void)memset(&tx_msg, 0, sizeof(tx_msg));
    tx_msg.identifier       = id;
    tx_msg.data_length_code = (len > 8) ? 8 : len;
    tx_msg.extd             = 0;
    tx_msg.rtr              = 0;

    if (data && len > 0)
    {
        (void)memcpy(tx_msg.data, data, tx_msg.data_length_code);
    }

    if (twai_transmit(&tx_msg, pdMS_TO_TICKS(100)) != ESP_OK)
    {
        return -1;
    }

    return 0;
}

/**
 * @brief  接收 CAN 帧
 *
 * @param  timeout_ms  0 为非阻塞（立即返回），> 0 为阻塞超时
 * @return 1: 有帧, 0: 无帧/超时
 */
static int esp32_canif_receive(uint32_t *id, uint8_t *data, uint8_t *len,
                               uint32_t timeout_ms)
{
    twai_message_t rx_msg;

    if (twai_receive(&rx_msg, pdMS_TO_TICKS(timeout_ms)) != ESP_OK)
    {
        return 0;
    }

    if (id)
    {
        *id  = rx_msg.identifier;
    }

    if (data && len)
    {
        *len = rx_msg.data_length_code;
        (void)memcpy(data, rx_msg.data, rx_msg.data_length_code);
    }

    return 1;
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
