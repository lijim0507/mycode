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
#include "isotp.h"
#include "uds.h"
#include "uds_port.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/
#define TAG                         "CANIF_DEMO"

#define CANIF_DEMO_TASK_STACK       4096
#define CANIF_DEMO_TASK_PRIO        5
#define CANIF_DEMO_TICK_MS          5

#define CANIF_DEMO_TX_PERIOD_MS       1000
#define CANIF_DEMO_FAKE_RX_PERIOD_MS  5000
#define CANIF_DEMO_UDS_TEST_PERIOD_MS 20000

#define CANIF_DEMO_RX_BROADCAST_ID  0x100U
#define CANIF_DEMO_TX_STATUS_ID     0x180U
#define CANIF_DEMO_RX_COMMAND_ID    0x200U
#define CANIF_DEMO_TX_RESPONSE_ID   0x201U
#define CANIF_DEMO_RX_UDS_ID        0x7E0U
#define CANIF_DEMO_TX_UDS_ID        0x7E8U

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
static void canif_demo_inject_uds_request(void);
static void canif_demo_rx_broadcast(void *user_data,
                                    const canif_port_frame_t *frame);
static void canif_demo_rx_command(void *user_data,
                                  const canif_port_frame_t *frame);
static void canif_demo_rx_uds(void *user_data,
                              const canif_port_frame_t *frame);
static void canif_demo_tx_confirm(void *user_data, uint8_t pdu_id, int result);
static int  canif_demo_uds_init(void);
static int  canif_demo_isotp_send(uint32_t id, const uint8_t *data, uint8_t len);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/
static canif_t  g_canif;
static uint32_t g_now_ms;
static uint32_t g_last_tx_ms;
static uint32_t g_last_fake_rx_ms;
static uint32_t g_last_uds_test_ms;
static uint32_t g_tx_ok_count;
static uint32_t g_tx_err_count;
static uint32_t g_rx_count;
static uint8_t  g_tx_seq;
static uint8_t  g_poll_error;

static const uds_config_t g_uds_config =
{
    .request_can_id  = CANIF_DEMO_RX_UDS_ID,
    .response_can_id = CANIF_DEMO_TX_UDS_ID,
};

/* 0x100：广播；0x200：命令；0x7E0：UDS 诊断请求 */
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
    {
        .can_id    = CANIF_DEMO_RX_UDS_ID,
        .can_mask  = 0x7FFU,
        .id_type   = CANIF_PORT_ID_STANDARD,
        .dlc       = 0,
        .always_on = 1,
        .handler   = canif_demo_rx_uds,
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
 * @return 0 成功；-1 获取 port、canif_init 或 UDS 初始化失败；-2 任务创建失败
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

    ret = canif_demo_uds_init();
    if (ret != 0)
    {
        ESP_LOGE(TAG, "canif_demo_uds_init failed");
        (void)canif_set_controller_mode(&g_canif, CANIF_CONTROLLER_STOPPED);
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
    ESP_LOGI(TAG, "UDS: request=0x7E0 response=0x7E8, tester present test 20s");
    ESP_LOGI(TAG, "timing: poll 5ms, status 1s, fake rx 5s; pdu mode by UDS 0x28");
    ESP_LOGI(TAG, "TWAI default 500 kbps, GPIO21/22; mode set by CANIF_TWAI_MODE");

    return 0;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief CanIf 演示任务（使用者自己的 poll 任务）
 *
 * 每 5 ms 调一次 canif_poll()，同时推进 UDS、状态帧和模拟 RX。
 *
 * @param param 未使用
 */
static void canif_demo_task(void *param)
{
    int ret;

    (void)param;

    g_last_tx_ms       = g_now_ms;
    g_last_fake_rx_ms  = g_now_ms;
    g_last_uds_test_ms = g_now_ms;

    for (;;)
    {
        vTaskDelay(pdMS_TO_TICKS(CANIF_DEMO_TICK_MS));
        g_now_ms += CANIF_DEMO_TICK_MS;

        uds_poll();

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

        if ((g_now_ms - g_last_uds_test_ms) >= CANIF_DEMO_UDS_TEST_PERIOD_MS)
        {
            g_last_uds_test_ms = g_now_ms;
            canif_demo_inject_uds_request();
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
 * @brief 注入一帧 UDS TesterPresent 请求
 *
 * ISO-TP 单帧格式：[0x02, 0x3E, 0x00]
 */
static void canif_demo_inject_uds_request(void)
{
    canif_port_frame_t frame;

    (void)memset(&frame, 0, sizeof(frame));
    frame.id         = CANIF_DEMO_RX_UDS_ID;
    frame.id_type    = CANIF_PORT_ID_STANDARD;
    frame.frame_type = CANIF_PORT_FRAME_DATA;
    frame.dlc        = 3;
    frame.data[0]    = 0x02U; /* ISO-TP single frame, payload length 2 */
    frame.data[1]    = 0x3EU; /* UDS TesterPresent */
    frame.data[2]    = 0x00U;

    ESP_LOGI(TAG, "inject UDS TesterPresent 0x%03X",
             (unsigned int)frame.id);
    canif_rx_indication(&g_canif, &frame);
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
 * @brief UDS 诊断帧接收回调
 *
 * @param user_data 未使用
 * @param frame 接收帧
 */
static void canif_demo_rx_uds(void *user_data,
                              const canif_port_frame_t *frame)
{
    (void)user_data;

    ESP_LOGI(TAG, "rx UDS 0x%03X len=%u",
             (unsigned int)frame->id, (unsigned int)frame->dlc);
    uds_feed_can_message(frame->id, frame->data, frame->dlc);
}

/**
 * @brief 初始化 demo 的 ISO-TP/UDS
 *
 * @return 0 成功；-1 初始化失败
 */
static int canif_demo_uds_init(void)
{
    isotp_config_t isotp_config = {
        .send   = canif_demo_isotp_send,
        .get_ms = canif_port_get_ms,
        .debug  = NULL,
    };

    if (isotp_init(&isotp_config) != ISOTP_RET_OK)
    {
        ESP_LOGE(TAG, "isotp_init failed");
        return -1;
    }

    if (uds_init(&g_uds_config) != 0)
    {
        ESP_LOGE(TAG, "uds_init failed");
        (void)isotp_deinit();
        return -1;
    }

    ESP_LOGI(TAG, "UDS ready: request=0x%03X response=0x%03X",
             CANIF_DEMO_RX_UDS_ID, CANIF_DEMO_TX_UDS_ID);

    return 0;
}

/**
 * @brief ISO-TP 发送适配：把完整 CAN 帧交给 CanIf 原始发送队列
 *
 * @param id CAN 仲裁 ID
 * @param data 数据指针
 * @param len 数据长度
 * @return 0 成功入队；-1 参数或发送失败
 */
static int canif_demo_isotp_send(uint32_t id, const uint8_t *data, uint8_t len)
{
    canif_port_frame_t frame;
    int ret;

    if (data == NULL || len > 8)
    {
        return -1;
    }

    (void)memset(&frame, 0, sizeof(frame));
    frame.id         = id;
    frame.id_type    = CANIF_PORT_ID_STANDARD;
    frame.frame_type = CANIF_PORT_FRAME_DATA;
    frame.dlc        = len;
    (void)memcpy(frame.data, data, len);

    ESP_LOGI(TAG, "tx UDS 0x%03X len=%u", (unsigned int)id, (unsigned int)len);

    ret = canif_transmit_raw(&g_canif, &frame, 1);
    return (ret == CANIF_OK) ? 0 : -1;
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
/*                          UDS Port Implementation                         */
/*   UDS 模块的移植点：Flash/复位/通信控制/DTC 均由应用层实现，             */
/*   集成到实际项目时整段替换。                                             */
/****************************************************************************/

/**
 * @brief 获取 Flash 扇区大小（demo 固定 4 KB）
 *
 * @param addr Flash 地址
 * @return 扇区大小
 */
uint32_t uds_port_flash_get_sector_size(uint32_t addr)
{
    (void)addr;
    return 4096U;
}

/**
 * @brief demo 不支持 Flash 擦除
 *
 * @param addr 起始地址
 * @param size 擦除大小
 * @return -1
 */
int uds_port_flash_erase(uint32_t addr, uint32_t size)
{
    (void)addr;
    (void)size;

    ESP_LOGW(TAG, "flash erase not supported in demo");
    return -1;
}

/**
 * @brief demo 不支持 Flash 写入
 *
 * @param addr 起始地址
 * @param data 数据指针
 * @param len 数据长度
 * @return -1
 */
int uds_port_flash_write(uint32_t addr, const uint8_t *data, uint32_t len)
{
    (void)addr;
    (void)data;
    (void)len;

    ESP_LOGW(TAG, "flash write not supported in demo");
    return -1;
}

/**
 * @brief demo 不支持 Flash 校验
 *
 * @param addr 起始地址
 * @param size 校验大小
 * @param out_crc CRC 输出指针
 * @return -1
 */
int uds_port_flash_verify(uint32_t addr, uint32_t size, uint32_t *out_crc)
{
    (void)addr;
    (void)size;

    if (out_crc != NULL)
    {
        *out_crc = 0;
    }

    ESP_LOGW(TAG, "flash verify not supported in demo");
    return -1;
}

/**
 * @brief ECU 复位请求（demo 只打印，不真正复位）
 */
void uds_port_ecu_reset(void)
{
    ESP_LOGW(TAG, "ECU reset requested; demo ignores reset");
}

/**
 * @brief 通信控制：映射到 CanIf 的 PDU 模式
 *
 * @param sub_func 0x00=EnableRxTx, 0x01=EnableRxDisableTx, 0x03=DisableRxTx
 * @param comm_type 通信类型
 */
void uds_port_comm_control(uint8_t sub_func, uint8_t comm_type)
{
    canif_pdu_mode_t mode;
    int ret;

    switch (sub_func)
    {
    case 0x00:
        mode = CANIF_PDU_MODE_ONLINE;
        break;
    case 0x01:
        mode = CANIF_PDU_MODE_TX_OFFLINE;
        break;
    case 0x03:
        mode = CANIF_PDU_MODE_OFFLINE;
        break;
    default:
        ESP_LOGW(TAG, "comm control sub=0x%02X type=0x%02X not supported",
                 (unsigned int)sub_func, (unsigned int)comm_type);
        return;
    }

    ret = canif_set_pdu_mode(&g_canif, mode);
    if (ret != CANIF_OK)
    {
        ESP_LOGE(TAG, "canif_set_pdu_mode failed: %d", ret);
        return;
    }

    ESP_LOGI(TAG, "comm control sub=0x%02X type=0x%02X -> pdu_mode=%d",
             (unsigned int)sub_func, (unsigned int)comm_type, (int)mode);
}

/**
 * @brief DTC 设置控制（demo 只打印）
 *
 * @param on_off 0x01=On, 0x02=Off
 */
void uds_port_dtc_control(uint8_t on_off)
{
    ESP_LOGI(TAG, "DTC setting 0x%02X (demo)", (unsigned int)on_off);
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
