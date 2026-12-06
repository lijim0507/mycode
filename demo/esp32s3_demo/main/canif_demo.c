/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "canif_demo.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "esp_timer.h"

#include "canif.h"
#include "canif_port.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/
#define TAG                         "CANIF_DEMO"

#define CANIF_DEMO_TASK_STACK       4096
#define CANIF_DEMO_TASK_PRIO        5
#define CANIF_DEMO_TICK_MS          5

#define CANIF_DEMO_TX_PERIOD_MS       1000
#define CANIF_DEMO_FAKE_RX_PERIOD_MS  5000
#define CANIF_DEMO_MODE_TOGGLE_MS     10000

#define CANIF_DEMO_RX_BROADCAST_ID  0x100U
#define CANIF_DEMO_TX_STATUS_ID     0x180U
#define CANIF_DEMO_RX_COMMAND_ID    0x200U
#define CANIF_DEMO_TX_RESPONSE_ID   0x201U

#define CANIF_DEMO_PDU_STATUS       0U
#define CANIF_DEMO_PDU_RESPONSE     1U

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                         Prototypes Of Local Functions                    */
/****************************************************************************/
static void canif_demo_task(void *param);
static void canif_demo_send_status(void);
static void canif_demo_inject_fake_rx(void);
static void canif_demo_toggle_pdu_mode(void);
static void canif_demo_rx_broadcast(void *user_data,
                                    const canif_port_frame_t *frame);
static void canif_demo_rx_command(void *user_data,
                                  const canif_port_frame_t *frame);
static void canif_demo_tx_confirm(void *user_data, uint8_t pdu_id, int result);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/
static canif_t  g_canif;
static uint32_t g_now_ms;
static uint32_t g_last_tx_ms;
static uint32_t g_last_fake_rx_ms;
static uint32_t g_last_mode_toggle_ms;
static uint32_t g_tx_ok_count;
static uint32_t g_tx_err_count;
static uint32_t g_rx_count;
static uint8_t  g_tx_seq;
static uint8_t  g_poll_error;

/* 0x100：广播帧，只打印；0x200：命令帧，触发 0x201 响应 */
static const canif_rx_pdu_t g_rx_pdus[] =
{
    {
        .can_id    = CANIF_DEMO_RX_BROADCAST_ID,
        .can_mask  = 0x7FFU,
        .id_type   = CANIF_PORT_ID_STANDARD,
        .dlc       = 0,
        .always_on = 1,
        .handler   = canif_demo_rx_broadcast,
        .user_data = NULL,
    },
    {
        .can_id    = CANIF_DEMO_RX_COMMAND_ID,
        .can_mask  = 0x7FFU,
        .id_type   = CANIF_PORT_ID_STANDARD,
        .dlc       = 0,
        .always_on = 1,
        .handler   = canif_demo_rx_command,
        .user_data = NULL,
    },
};

/* 0x180：周期状态；0x201：命令响应。两者都受 PDU 模式控制 */
static const canif_tx_pdu_t g_tx_pdus[] =
{
    {
        .pdu_id    = CANIF_DEMO_PDU_STATUS,
        .always_on = 0,
        .dlc       = 8,
        .can_id    = CANIF_DEMO_TX_STATUS_ID,
        .id_type   = CANIF_PORT_ID_STANDARD,
        .confirm   = canif_demo_tx_confirm,
        .user_data = NULL,
    },
    {
        .pdu_id    = CANIF_DEMO_PDU_RESPONSE,
        .always_on = 0,
        .dlc       = 8,
        .can_id    = CANIF_DEMO_TX_RESPONSE_ID,
        .id_type   = CANIF_PORT_ID_STANDARD,
        .confirm   = canif_demo_tx_confirm,
        .user_data = NULL,
    },
};

static canif_config_t g_canif_config =
{
    .rx_table = g_rx_pdus,
    .rx_count = (uint16_t)(sizeof(g_rx_pdus) / sizeof(g_rx_pdus[0])),
    .tx_table = g_tx_pdus,
    .tx_count = (uint16_t)(sizeof(g_tx_pdus) / sizeof(g_tx_pdus[0])),
    .trcv     = NULL,
};

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 启动 CanIf 演示
 *
 * @return 0 成功；-1 获取 port 或 canif_init 失败；-2 任务创建失败
 */
int canif_demo_start(void)
{
    int ret;

    /* 显式把平台默认 port 赋给 demo 的配置，不再依赖 CanIf 内部默认实例 */
    g_canif_config.port = canif_port_get_driver();
    if (g_canif_config.port == NULL)
    {
        ESP_LOGE(TAG, "canif_port_get_driver returned NULL");
        return -1;
    }

    ret = canif_init(&g_canif, &g_canif_config);
    if (ret != CANIF_OK)
    {
        ESP_LOGE(TAG, "canif_init failed: %d", ret);
        return -1;
    }

    if (xTaskCreate(canif_demo_task, "canif_demo", CANIF_DEMO_TASK_STACK,
                    NULL, CANIF_DEMO_TASK_PRIO, NULL) != pdPASS)
    {
        ESP_LOGE(TAG, "create canif demo task failed");
        (void)canif_set_controller_mode(&g_canif, CANIF_CONTROLLER_STOPPED);
        return -2;
    }

    ESP_LOGI(TAG, "started: status=0x%03X broadcast=0x%03X command=0x%03X response=0x%03X",
             CANIF_DEMO_TX_STATUS_ID, CANIF_DEMO_RX_BROADCAST_ID,
             CANIF_DEMO_RX_COMMAND_ID, CANIF_DEMO_TX_RESPONSE_ID);
    ESP_LOGI(TAG, "timing: poll 5ms, status 1s, fake rx 5s, pdu mode toggle 10s");
    ESP_LOGI(TAG, "TWAI default 500 kbps, GPIO21/22; mode set by CANIF_TWAI_MODE");

    return 0;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief CanIf 演示任务（使用者自己的 poll 任务）
 *
 * 每 5 ms 调一次 canif_poll()，同时推进状态帧、模拟 RX 和 PDU 模式切换。
 *
 * @param param 未使用
 */
static void canif_demo_task(void *param)
{
    int ret;

    (void)param;

    g_last_tx_ms          = g_now_ms;
    g_last_fake_rx_ms     = g_now_ms;
    g_last_mode_toggle_ms = g_now_ms;

    for (;;)
    {
        vTaskDelay(pdMS_TO_TICKS(CANIF_DEMO_TICK_MS));
        g_now_ms += CANIF_DEMO_TICK_MS;

        if ((g_now_ms - g_last_mode_toggle_ms) >= CANIF_DEMO_MODE_TOGGLE_MS)
        {
            g_last_mode_toggle_ms = g_now_ms;
            canif_demo_toggle_pdu_mode();
        }

        if ((g_now_ms - g_last_tx_ms) >= CANIF_DEMO_TX_PERIOD_MS)
        {
            g_last_tx_ms = g_now_ms;
            canif_demo_send_status();
        }

        if ((g_now_ms - g_last_fake_rx_ms) >= CANIF_DEMO_FAKE_RX_PERIOD_MS)
        {
            g_last_fake_rx_ms = g_now_ms;
            canif_demo_inject_fake_rx();
        }

        ret = canif_poll(&g_canif);
        if (ret < 0)
        {
            if (!g_poll_error)
            {
                ESP_LOGW(TAG, "canif_poll failed: %d", ret);
                g_poll_error = 1;
            }
        }
        else
        {
            g_poll_error = 0;
        }
    }
}

/**
 * @brief 发送一帧状态并打印当前 CanIf 状态
 *
 * 状态帧格式：[seq, state, uptime_ms(4), tx_ok, rx_count]
 */
static void canif_demo_send_status(void)
{
    canif_status_t status;
    uint8_t        data[8];
    uint32_t       uptime_ms;
    int            ret;

    uptime_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);

    data[0] = g_tx_seq++;
    data[1] = (uint8_t)canif_get_state(&g_canif);
    data[2] = (uint8_t)(uptime_ms & 0xFFU);
    data[3] = (uint8_t)((uptime_ms >> 8) & 0xFFU);
    data[4] = (uint8_t)((uptime_ms >> 16) & 0xFFU);
    data[5] = (uint8_t)((uptime_ms >> 24) & 0xFFU);
    data[6] = (uint8_t)g_tx_ok_count;
    data[7] = (uint8_t)g_rx_count;

    ret = canif_transmit(&g_canif, CANIF_DEMO_PDU_STATUS,
                         data, (uint8_t)sizeof(data));
    if (ret != CANIF_OK)
    {
        ESP_LOGW(TAG, "tx status failed: %d", ret);
    }

    ret = canif_get_status(&g_canif, &status);
    if (ret == CANIF_OK)
    {
        ESP_LOGI(TAG, "state=%d pdu_mode=%d txq=%u tx_ok=%lu tx_err=%lu rx=%lu bus_off=%lu drop=%lu",
                 (int)status.state,
                 (int)status.pdu_mode,
                 (unsigned int)status.tx_queue_count,
                 (unsigned long)g_tx_ok_count,
                 (unsigned long)g_tx_err_count,
                 (unsigned long)g_rx_count,
                 (unsigned long)status.bus_off_count,
                 (unsigned long)status.tx_dropped);
    }
    else
    {
        ESP_LOGW(TAG, "get status failed: %d", ret);
    }
}

/**
 * @brief 注入一帧广播和一帧命令，模拟外部 CAN 节点
 *
 * 单板自测时没有第二个节点，用 canif_rx_indication() 走一遍真实 RX 分发。
 */
static void canif_demo_inject_fake_rx(void)
{
    canif_port_frame_t frame;

    (void)memset(&frame, 0, sizeof(frame));
    frame.id         = CANIF_DEMO_RX_BROADCAST_ID;
    frame.id_type    = CANIF_PORT_ID_STANDARD;
    frame.frame_type = CANIF_PORT_FRAME_DATA;
    frame.dlc        = 2;
    /* 模拟外部广播：0x5A + 序号 */
    frame.data[0]    = 0x5AU;
    frame.data[1]    = g_tx_seq;

    ESP_LOGI(TAG, "inject broadcast 0x%03X", (unsigned int)frame.id);
    canif_rx_indication(&g_canif, &frame);

    (void)memset(&frame, 0, sizeof(frame));
    frame.id         = CANIF_DEMO_RX_COMMAND_ID;
    frame.id_type    = CANIF_PORT_ID_STANDARD;
    frame.frame_type = CANIF_PORT_FRAME_DATA;
    frame.dlc        = 3;
    /* 模拟外部命令：cmd=0x01 + 序号 + 固定尾字节 */
    frame.data[0]    = 0x01U;
    frame.data[1]    = g_tx_seq;
    frame.data[2]    = 0x5AU;

    ESP_LOGI(TAG, "inject command 0x%03X", (unsigned int)frame.id);
    canif_rx_indication(&g_canif, &frame);
}

/**
 * @brief 在 ONLINE / TX_OFFLINE 之间切换 PDU 模式
 */
static void canif_demo_toggle_pdu_mode(void)
{
    canif_status_t   status;
    canif_pdu_mode_t next_mode;
    int              ret;

    ret = canif_get_status(&g_canif, &status);
    if (ret != CANIF_OK)
    {
        ESP_LOGE(TAG, "get status failed: %d", ret);
        return;
    }

    next_mode = (status.pdu_mode == CANIF_PDU_MODE_ONLINE) ?
                CANIF_PDU_MODE_TX_OFFLINE : CANIF_PDU_MODE_ONLINE;

    ret = canif_set_pdu_mode(&g_canif, next_mode);
    if (ret != CANIF_OK)
    {
        ESP_LOGE(TAG, "set pdu mode failed: %d", ret);
        return;
    }

    ESP_LOGI(TAG, "pdu mode -> %s",
             (next_mode == CANIF_PDU_MODE_ONLINE) ? "ONLINE" : "TX_OFFLINE");
}

/**
 * @brief 广播帧接收回调
 *
 * @param user_data 未使用
 * @param frame 接收帧
 */
static void canif_demo_rx_broadcast(void *user_data,
                                    const canif_port_frame_t *frame)
{
    uint8_t value;

    (void)user_data;

    value = (frame->dlc > 0) ? frame->data[0] : 0U;
    g_rx_count++;

    ESP_LOGI(TAG, "rx broadcast 0x%03X len=%u value=0x%02X",
             (unsigned int)frame->id,
             (unsigned int)frame->dlc,
             (unsigned int)value);
}

/**
 * @brief 命令帧接收回调，回复一帧响应
 *
 * 响应格式：[0xA5, cmd, seq, rx_count, uptime_ms(4)]
 *
 * @param user_data 未使用
 * @param frame 接收帧
 */
static void canif_demo_rx_command(void *user_data,
                                  const canif_port_frame_t *frame)
{
    uint8_t  response[8];
    uint8_t  command;
    uint32_t uptime_ms;
    int      ret;

    (void)user_data;

    command   = (frame->dlc > 0) ? frame->data[0] : 0U;
    uptime_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);
    g_rx_count++;

    ESP_LOGI(TAG, "rx command 0x%03X len=%u cmd=0x%02X",
             (unsigned int)frame->id,
             (unsigned int)frame->dlc,
             (unsigned int)command);

    response[0] = 0xA5U;
    response[1] = command;
    response[2] = g_tx_seq;
    response[3] = (uint8_t)(g_rx_count & 0xFFU);
    response[4] = (uint8_t)(uptime_ms & 0xFFU);
    response[5] = (uint8_t)((uptime_ms >> 8) & 0xFFU);
    response[6] = (uint8_t)((uptime_ms >> 16) & 0xFFU);
    response[7] = (uint8_t)((uptime_ms >> 24) & 0xFFU);

    ret = canif_transmit(&g_canif, CANIF_DEMO_PDU_RESPONSE,
                         response, (uint8_t)sizeof(response));
    if (ret != CANIF_OK)
    {
        ESP_LOGW(TAG, "tx response failed: %d", ret);
    }
}

/**
 * @brief Tx 发送结果回调
 *
 * @param user_data 未使用
 * @param pdu_id 发送的 PDU 编号
 * @param result CANIF_OK 或 CANIF_ERR_DRIVER
 */
static void canif_demo_tx_confirm(void *user_data, uint8_t pdu_id, int result)
{
    (void)user_data;

    if (result == CANIF_OK)
    {
        g_tx_ok_count++;
        ESP_LOGI(TAG, "tx confirm pdu=%u ok", (unsigned int)pdu_id);
    }
    else
    {
        g_tx_err_count++;
        ESP_LOGW(TAG, "tx confirm pdu=%u failed: %d",
                 (unsigned int)pdu_id, result);
    }
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
