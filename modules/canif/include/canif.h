#ifndef __CANIF_H_
#define __CANIF_H_

/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>

#include "canif_config.h"
#include "canif_port_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

#define CANIF_OK                  0   /* 操作成功 */
#define CANIF_ERR_STATE          -1   /* 实例未初始化、控制器未启动或 bus-off */
#define CANIF_ERR_PDU            -2   /* Tx PDU 不在配置表中 */
#define CANIF_ERR_MODE           -3   /* PDU 或控制器模式不允许当前操作 */
#define CANIF_ERR_DRIVER         -4   /* port 驱动操作失败 */
#define CANIF_ERR_PARAM          -5   /* 参数或配置无效 */
#define CANIF_ERR_BUSY           -6   /* Tx 队列已满 */
#define CANIF_ERR_UNSUPPORTED    -7   /* port 不支持该操作 */

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief CanIf 控制器状态
 */
typedef enum
{
    CANIF_STATE_STOPPED = 0, /* 控制器已停止 */
    CANIF_STATE_STARTED,     /* 控制器已启动 */
    CANIF_STATE_BUS_OFF,     /* 控制器处于 bus-off */
} canif_state_t;

/**
 * @brief 控制器启动 / 停止命令
 */
typedef enum
{
    CANIF_CONTROLLER_STOPPED = 0, /* 停止控制器 */
    CANIF_CONTROLLER_STARTED,     /* 启动控制器 */
} canif_controller_mode_t;

/**
 * @brief PDU 通信模式
 *
 * 数值与 UDS 0x28 子功能对齐，便于通信控制直接映射。
 */
typedef enum
{
    CANIF_PDU_MODE_OFFLINE    = 0x00, /* 停收停发 */
    CANIF_PDU_MODE_TX_OFFLINE = 0x01, /* 只收不发 */
    CANIF_PDU_MODE_ONLINE     = 0x02, /* 正常收发 */
} canif_pdu_mode_t;

/**
 * @brief 收发器模式
 */
typedef enum
{
    CANIF_TRCV_MODE_NORMAL = 0, /* 正常工作 */
    CANIF_TRCV_MODE_STANDBY,    /* 待机 */
    CANIF_TRCV_MODE_SLEEP,      /* 睡眠 */
} canif_trcv_mode_t;

/**
 * @brief Rx PDU 回调
 *
 * 回调在调用 canif_poll() 或 canif_rx_indication() 的上下文同步执行；
 * frame 仅在回调期间有效。
 */
typedef void (*canif_rx_handler_t)(void *user_data, const canif_port_frame_t *frame);

/**
 * @brief Tx PDU 确认回调
 *
 * result 为 CANIF_OK 或 CANIF_ERR_DRIVER；具体“成功”语义由 port 决定。
 */
typedef void (*canif_tx_confirm_t)(void *user_data, uint8_t pdu_id, int result);

/**
 * @brief Rx PDU 配置
 *
 * 表项必须是静态存储，生命周期覆盖 CanIf 实例运行期。
 */
typedef struct
{
    uint32_t             can_id;     /* 匹配 CAN ID */
    uint32_t             can_mask;   /* 匹配掩码，标准帧常用 0x7FF */
    canif_port_id_type_t id_type;    /* 标准帧 / 扩展帧 */
    uint8_t              dlc;        /* 0 = 不校验，非 0 = 精确匹配 */
    uint8_t              always_on;  /* 1 = 不受 PDU 模式影响 */
    canif_rx_handler_t   handler;    /* 接收回调，可为 NULL */
    void                *user_data;  /* 回调上下文 */
} canif_rx_pdu_t;

/**
 * @brief Tx PDU 配置
 *
 * 表项必须是静态存储，生命周期覆盖 CanIf 实例运行期。
 */
typedef struct
{
    uint8_t              pdu_id;     /* 上层使用的 PDU 编号 */
    uint8_t              always_on;  /* 1 = 不受 PDU 模式影响 */
    uint8_t              dlc;        /* 0 = 不限制，非 0 = 最大长度 */
    uint32_t             can_id;     /* 实际发出的 CAN ID */
    canif_port_id_type_t id_type;    /* 标准帧 / 扩展帧 */
    canif_tx_confirm_t   confirm;    /* 发送结果回调，可为 NULL */
    void                *user_data;  /* 回调上下文 */
} canif_tx_pdu_t;

/**
 * @brief 收发器硬件抽象接口
 */
typedef struct
{
    int (*set_mode)(void *ctx, canif_trcv_mode_t mode); /* 设置收发器模式 */
    int (*get_mode)(void *ctx, canif_trcv_mode_t *mode); /* 读取收发器模式 */
} canif_trcv_ops_t;

/**
 * @brief 收发器实例
 */
typedef struct
{
    const canif_trcv_ops_t *ops; /* 硬件操作表 */
    void                   *ctx; /* 实例上下文 */
} canif_trcv_t;

/**
 * @brief CanIf 实例配置
 *
 * PDU 表和 config 必须是静态存储，生命周期覆盖 CanIf 实例运行期。
 */
typedef struct
{
    const canif_port_t   *port;      /* NULL = 使用平台默认控制器 */
    const canif_rx_pdu_t *rx_table;  /* Rx PDU 表 */
    uint16_t              rx_count;  /* Rx PDU 数量 */
    const canif_tx_pdu_t *tx_table;  /* Tx PDU 表 */
    uint16_t              tx_count;  /* Tx PDU 数量 */
    const canif_trcv_t   *trcv;      /* 可选收发器，可为 NULL */
} canif_config_t;

/**
 * @brief 内部 Tx 队列请求
 */
typedef struct
{
    uint8_t            pdu_id;   /* 对应的 Tx PDU 编号 */
    uint8_t            has_pdu;  /* 1 = 需要 confirm 回调，0 = 原始帧 */
    canif_port_frame_t frame;    /* 待发送帧 */
} canif_tx_request_t;

/**
 * @brief CanIf 实例
 *
 * 每个 CAN 控制器一个实例；默认实例由 canif_default() 返回。
 * 模块状态放在实例内，默认实例仅用于单控制器兼容。
 * 一个实例只能有一个 poll owner。
 * 实例必须先清零再传给 canif_init()。
 */
typedef struct
{
    const canif_config_t *config;        /* 配置表 */
    const canif_port_t   *port;          /* 硬件控制器 */
    canif_state_t         state;         /* 控制器状态 */
    canif_pdu_mode_t      pdu_mode;      /* 当前 PDU 模式 */
    uint8_t               initialized;   /* 1 = 已初始化 */
    uint32_t              bus_off_ms;    /* 最近一次 bus-off 时间 */
    uint32_t              bus_off_count; /* bus-off 次数 */
    uint32_t              tx_dropped;    /* Tx 队列满丢弃次数 */
    canif_tx_request_t    tx_queue[CANIF_TX_QUEUE_SIZE]; /* Tx 队列 */
    uint16_t              tx_head;       /* 队列头 */
    uint16_t              tx_tail;       /* 队列尾 */
    uint16_t              tx_count;      /* 当前队列长度 */
} canif_t;

/**
 * @brief CanIf 状态快照
 */
typedef struct
{
    canif_state_t    state;          /* 控制器状态 */
    canif_pdu_mode_t pdu_mode;       /* 当前 PDU 模式 */
    uint8_t          tx_error_count; /* 发送错误计数 */
    uint8_t          rx_error_count; /* 接收错误计数 */
    uint16_t         tx_queue_count; /* 待发送帧数 */
    uint32_t         bus_off_count;  /* bus-off 次数 */
    uint32_t         tx_dropped;     /* Tx 队列满丢弃次数 */
} canif_status_t;

/****************************************************************************/
/*                          Exported Variables                              */
/****************************************************************************/

/****************************************************************************/
/*                         Exported Functions                               */
/****************************************************************************/

/*
 * 线程模型：
 * CanIf 不创建任务；使用者在主循环或自己的 RTOS 任务中周期调用 canif_poll()。
 * canif_rx_indication() 可在接收任务或 ISR 中调用，回调必须满足对应上下文要求；
 * 其余涉及状态的 API 使用互斥锁，应在任务或主循环上下文调用。
 */

/**
 * @brief 初始化一个 CanIf 实例
 *
 * @note 实例必须先清零；静态实例默认满足，栈上实例应使用 canif_t canif = {0};。
 *       重复调用会直接返回 CANIF_OK。
 *       config->port 为 NULL 时使用平台默认控制器。
 *       只初始化 port 和状态，不创建任务；初始化后必须由使用者周期调用 canif_poll()。
 *
 * @param canif CanIf 实例指针
 * @param config 配置表指针，生命周期必须覆盖实例运行期
 * @return CANIF_OK 成功；CANIF_ERR_PARAM 实例、配置或 port 接口无效；
 *         CANIF_ERR_DRIVER 互斥锁或 port 初始化失败
 */
int canif_init(canif_t *canif, const canif_config_t *config);

/**
 * @brief 初始化默认 CanIf 实例
 *
 * @param config 配置表指针
 * @return CANIF_OK 成功；CANIF_ERR_PARAM 配置或 port 接口无效；
 *         CANIF_ERR_DRIVER 互斥锁或 port 初始化失败
 */
int canif_init_default(const canif_config_t *config);

/**
 * @brief 获取默认 CanIf 实例
 *
 * @return 默认实例指针
 */
canif_t *canif_default(void);

/**
 * @brief 非阻塞单步服务
 *
 * 排空 RX、处理 bus-off、排空 TX 队列。必须在 canif_init() 之后周期调用；
 * 一个实例只能有一个 poll owner。
 *
 * @param canif CanIf 实例指针
 * @return >=0 本轮处理的 RX 帧数；CANIF_ERR_STATE 实例未初始化；
 *         CANIF_ERR_DRIVER port 接收错误
 */
int canif_poll(canif_t *canif);

/**
 * @brief 按 Tx PDU 编号发送一帧
 *
 * 入队成功即返回 CANIF_OK，实际发送结果通过 PDU 的 confirm 回调返回。
 * confirm 的“成功”含义由 port 决定；ESP32 port 表示已写入控制器发送队列。
 * confirm 回调在调用 canif_poll() 的上下文执行。
 *
 * @param canif CanIf 实例指针
 * @param pdu_id 配置表中的 Tx PDU 编号
 * @param data 数据指针
 * @param len 数据长度，单位字节
 * @return CANIF_OK 成功入队；CANIF_ERR_STATE 实例未初始化或控制器未启动；
 *         CANIF_ERR_PDU PDU 不存在；CANIF_ERR_MODE PDU 模式禁止发送；
 *         CANIF_ERR_PARAM 数据指针或长度无效；CANIF_ERR_BUSY 发送队列已满
 */
int canif_transmit(canif_t *canif, uint8_t pdu_id, const uint8_t *data, uint8_t len);

/**
 * @brief 按原始 CAN ID 发送一帧，不经过 PDU 表
 *
 * 用于 ISO-TP 等需要动态 ID 的协议；仍受控制器状态和 PDU 模式约束。
 * 原始帧没有 PDU confirm 回调，发送失败不会异步通知。
 *
 * @param canif CanIf 实例指针
 * @param frame CAN 帧指针
 * @param always_on 非 0 表示不受 PDU 模式影响
 * @return CANIF_OK 成功入队；CANIF_ERR_STATE 实例未初始化或控制器未启动；
 *         CANIF_ERR_MODE PDU 模式禁止发送；CANIF_ERR_PARAM 帧指针、ID 类型或长度无效；
 *         CANIF_ERR_BUSY 发送队列已满
 */
int canif_transmit_raw(canif_t *canif, const canif_port_frame_t *frame, uint8_t always_on);

/**
 * @brief 读取当前控制器状态
 *
 * @param canif CanIf 实例指针
 * @return CANIF_STATE_STOPPED 已停止；CANIF_STATE_STARTED 已启动；
 *         CANIF_STATE_BUS_OFF 处于 bus-off
 */
canif_state_t canif_get_state(canif_t *canif);

/**
 * @brief 读取当前 CanIf 状态
 *
 * @param canif CanIf 实例指针
 * @param status 状态输出指针
 * @return CANIF_OK 成功；CANIF_ERR_PARAM 实例未初始化或 status 为空
 */
int canif_get_status(canif_t *canif, canif_status_t *status);

/**
 * @brief 设置 PDU 模式
 *
 * @param canif CanIf 实例指针
 * @param mode 目标 PDU 模式
 * @return CANIF_OK 成功；CANIF_ERR_STATE 实例未初始化；CANIF_ERR_MODE 模式无效
 */
int canif_set_pdu_mode(canif_t *canif, canif_pdu_mode_t mode);

/**
 * @brief 启动或停止控制器
 *
 * @param canif CanIf 实例指针
 * @param mode 目标控制器模式
 * @return CANIF_OK 成功；CANIF_ERR_STATE 实例未初始化或 bus-off 期间拒绝启动；
 *         CANIF_ERR_MODE 模式无效；CANIF_ERR_UNSUPPORTED port 不支持控制器启停；
 *         CANIF_ERR_DRIVER port 操作失败
 */
int canif_set_controller_mode(canif_t *canif, canif_controller_mode_t mode);

/**
 * @brief 设置收发器模式
 *
 * @param canif CanIf 实例指针
 * @param mode 目标收发器模式
 * @return CANIF_OK 成功；CANIF_ERR_STATE 实例未初始化；CANIF_ERR_UNSUPPORTED 未配置收发器；
 *         CANIF_ERR_MODE 模式无效；CANIF_ERR_DRIVER 收发器操作失败
 */
int canif_set_transceiver_mode(canif_t *canif, canif_trcv_mode_t mode);

/**
 * @brief 设置硬件接收过滤器
 *
 * @param canif CanIf 实例指针
 * @param filter 过滤器指针
 * @return CANIF_OK 成功；CANIF_ERR_PARAM 实例未初始化或 filter 为空；
 *         CANIF_ERR_UNSUPPORTED port 不支持硬件过滤器；CANIF_ERR_DRIVER port 操作失败
 */
int canif_set_filter(canif_t *canif, const canif_port_filter_t *filter);

/**
 * @brief 向 CanIf 注入一帧接收数据
 *
 * 处理函数在调用者上下文同步执行；从 ISR 调用时，处理函数必须满足 ISR 安全要求。
 *
 * @param canif CanIf 实例指针
 * @param frame 接收帧指针，仅在调用期间有效
 */
void canif_rx_indication(canif_t *canif, const canif_port_frame_t *frame);

/**
 * @brief 通知 CanIf 控制器进入 bus-off
 *
 * 由 canif_poll() 或上层在任务/主循环上下文调用。
 *
 * @param canif CanIf 实例指针
 */
void canif_controller_bus_off(canif_t *canif);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
