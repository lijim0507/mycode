#ifndef __CANIF_H_
#define __CANIF_H_

/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>

#include "can_port.h"
#include "canif_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

#define CANIF_OK                  0
#define CANIF_ERR_STATE          -1   /* 控制器未启动或处于 bus-off */
#define CANIF_ERR_PDU            -2   /* Tx PDU 未在配置表中定义 */
#define CANIF_ERR_MODE           -3   /* PDU 模式或参数不允许当前操作 */
#define CANIF_ERR_DRIVER         -4   /* 驱动收发失败 */

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

typedef enum
{
    CANIF_STATE_STOPPED = 0,
    CANIF_STATE_STARTED,
    CANIF_STATE_BUS_OFF,
} canif_state_t;

typedef enum
{
    CANIF_CONTROLLER_STOPPED = 0,
    CANIF_CONTROLLER_STARTED,
} canif_controller_mode_t;

/* 与 UDS 0x28 子功能取值一致，便于通信控制直接映射 */
typedef enum
{
    CANIF_PDU_MODE_OFFLINE    = 0x00,   /* 普通 PDU 停收停发 */
    CANIF_PDU_MODE_TX_OFFLINE = 0x01,   /* 只收不发 */
    CANIF_PDU_MODE_ONLINE     = 0x02,
} canif_pdu_mode_t;

/* 运行在接收任务上下文，不得阻塞 */
typedef void (*canif_handler_t)(uint32_t id, const uint8_t *data, uint8_t len);

/* 发送结果回调：result 为 CANIF_OK 或负值 */
typedef void (*canif_tx_confirm_t)(uint8_t pdu_id, int result);

typedef struct
{
    uint32_t          can_id;         /* 基准 CAN ID，低位由 can_mask 屏蔽 */
    uint32_t          can_mask;       /* 0x7FF 表示精确匹配 */
    canif_handler_t   handler;        /* 可为 NULL，用于占位或临时停用 */
    uint8_t           always_on;      /* 1 = 不受 PDU 模式影响，诊断帧用 */
} canif_rx_pdu_t;

typedef struct
{
    uint8_t              pdu_id;      /* 上层使用的 PDU 编号 */
    uint32_t             can_id;      /* 实际发出的 CAN ID */
    uint8_t              always_on;   /* 1 = 不受 PDU 模式影响 */
    canif_tx_confirm_t   confirm;     /* 可为 NULL */
} canif_tx_pdu_t;

/*
 * PDU 表由应用提供，canif 不持有任何业务条目。
 * 表本身必须是静态存储，canif_init() 之后不得释放或修改。
 */
typedef struct
{
    const canif_rx_pdu_t *rx_table;
    uint8_t               rx_count;
    const canif_tx_pdu_t *tx_table;
    uint8_t               tx_count;
} canif_config_t;

/****************************************************************************/
/*                         Exported Functions                               */
/****************************************************************************/

/**
 * @brief 初始化 CAN 控制器并启动接收任务
 *
 * 本模块只负责总线，不感知任何上层协议。PDU 表由应用传入；
 * 需要诊断时，应用自行初始化 UDS / ISO-TP，并把 uds_feed_can_message
 * 作为 Rx PDU 的 handler 填进表里。
 *
 * @param config PDU 表配置，可为 NULL（不路由任何帧）
 * @return CANIF_OK 成功，负值为错误码
 *
 * 重复调用直接返回 CANIF_OK，不会重建控制器，也不会替换已生效的 PDU 表。
 */
int canif_init(const canif_config_t *config);

/**
 * @brief 按 Tx PDU 表发送一帧
 *
 * @param pdu_id 配置表中的 PDU 编号
 * @param data   数据指针
 * @param len    数据长度（经典 CAN 最大 8）
 * @return CANIF_OK 成功，负值为错误码
 */
int canif_transmit(uint8_t pdu_id, const uint8_t *data, uint8_t len);

/**
 * @brief 获取 CAN 传输能力，供 ISO-TP 等自行收发帧的协议注入使用
 */
const can_port_driver_t *canif_get_transport(void);

/**
 * @brief 读取当前控制器状态
 */
canif_state_t canif_get_state(void);

/**
 * @brief 设置 PDU 模式（通信控制），只影响 always_on 为 0 的条目
 */
int canif_set_pdu_mode(canif_pdu_mode_t mode);

/**
 * @brief 启动 / 停止控制器
 */
int canif_set_controller_mode(canif_controller_mode_t mode);

/**
 * @brief 帧接收入口，由接收任务调用；中断驱动的移植可由 ISR 直接调用
 *
 * 处理函数在调用者上下文同步执行，因此本函数不得做耗时操作。
 */
void canif_rx_indication(uint32_t id, const uint8_t *data, uint8_t len);

/**
 * @brief 控制器进入 bus-off，由接收任务检测到后调用
 */
void canif_controller_bus_off(void);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
