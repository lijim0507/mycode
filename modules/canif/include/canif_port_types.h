#ifndef __CANIF_PORT_TYPES_H_
#define __CANIF_PORT_TYPES_H_

/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

#define CANIF_PORT_OK              0   /* 操作成功 */
#define CANIF_PORT_ERR            -1   /* 通用错误 */
#define CANIF_PORT_BUSY           -2   /* 控制器暂时忙 */
#define CANIF_PORT_UNSUPPORTED    -3   /* 当前 port 不支持该操作 */

#define CANIF_PORT_MAX_DLC        64   /* 最大数据长度，兼容 CAN FD */

#define CANIF_PORT_FLAG_FD        (1U << 0) /* CAN FD 帧 */
#define CANIF_PORT_FLAG_BRS       (1U << 1) /* CAN FD 位速率切换 */
#define CANIF_PORT_FLAG_ESI       (1U << 2) /* CAN FD 错误状态指示 */

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/*
 * can_port_driver_t 仍由 modules/port demo/can_port.h 提供，供 ISO-TP/ODrive 使用；
 * CanIf 使用 canif_port_t 作为多实例硬件接口，避免重复定义 can_port_driver_t。
 */

/**
 * @brief CAN 帧 ID 类型
 */
typedef enum
{
    CANIF_PORT_ID_STANDARD = 0, /* 11-bit 标准帧 */
    CANIF_PORT_ID_EXTENDED,     /* 29-bit 扩展帧 */
} canif_port_id_type_t;

/**
 * @brief CAN 帧类型
 */
typedef enum
{
    CANIF_PORT_FRAME_DATA = 0, /* 数据帧 */
    CANIF_PORT_FRAME_REMOTE,   /* 远程帧 */
} canif_port_frame_type_t;

/**
 * @brief CAN 控制器状态
 */
typedef enum
{
    CANIF_PORT_STATE_STOPPED = 0, /* 控制器已停止 */
    CANIF_PORT_STATE_STARTED,     /* 控制器已启动 */
    CANIF_PORT_STATE_BUS_OFF,     /* 控制器处于 bus-off 或恢复中 */
} canif_port_state_t;

/**
 * @brief 统一 CAN 帧
 */
typedef struct
{
    uint32_t                id;         /* 11-bit 或 29-bit CAN ID */
    canif_port_id_type_t    id_type;    /* 标准帧 / 扩展帧 */
    canif_port_frame_type_t frame_type; /* 数据帧 / 远程帧 */
    uint8_t                 dlc;        /* 数据长度，单位字节 */
    uint8_t                 flags;      /* CANIF_PORT_FLAG_* 位掩码 */
    uint8_t                 data[CANIF_PORT_MAX_DLC];
} canif_port_frame_t;

/**
 * @brief 硬件接收过滤器
 */
typedef struct
{
    uint32_t             id;      /* 匹配 ID */
    uint32_t             mask;    /* 位掩码，0 表示忽略对应位 */
    canif_port_id_type_t id_type; /* 标准帧 / 扩展帧 */
} canif_port_filter_t;

/**
 * @brief CAN 控制器状态信息
 */
typedef struct
{
    canif_port_state_t state;          /* 控制器状态 */
    uint8_t            tx_error_count; /* 发送错误计数 */
    uint8_t            rx_error_count; /* 接收错误计数 */
} canif_port_status_t;

/**
 * @brief CAN 控制器硬件抽象接口
 *
 * @note ctx 是控制器实例上下文，不是硬件配置；引脚、时钟等参数仍由 port 实现文件内部宏定义，
 *       以保持 Port 层 init 自封装规则。
 *
 * 返回值约定：
 * init/deinit/set_filter/get_status/set_controller: 0 成功，负值失败
 * send: 0 成功，CANIF_PORT_BUSY 忙，负值失败
 * receive: 1 收到帧，0 超时，负值失败
 * recover: 0 已恢复，1 恢复中，负值失败
 */
typedef struct
{
    int (*init)(void *ctx);        /* 初始化控制器 */
    int (*deinit)(void *ctx);      /* 释放控制器 */
    int (*send)(void *ctx, const canif_port_frame_t *frame, uint32_t timeout_ms); /* 发送一帧 */
    int (*receive)(void *ctx, canif_port_frame_t *frame, uint32_t timeout_ms);    /* 接收一帧 */
    int (*set_filter)(void *ctx, const canif_port_filter_t *filter);              /* 设置硬件过滤器 */
    int (*get_status)(void *ctx, canif_port_status_t *status);                    /* 读取控制器状态 */
    int (*recover)(void *ctx, uint32_t timeout_ms);                               /* 推进 bus-off 恢复 */
    int (*set_controller)(void *ctx, int start);                                  /* 启动 / 停止控制器 */
} canif_port_ops_t;

/**
 * @brief CAN 控制器实例
 */
typedef struct
{
    const canif_port_ops_t *ops; /* 硬件操作表 */
    void                   *ctx; /* 控制器实例上下文 */
} canif_port_t;

/****************************************************************************/
/*                          Exported Variables                              */
/****************************************************************************/

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
