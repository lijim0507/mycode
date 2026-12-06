#ifndef __ISOTP_H_
#define __ISOTP_H_

#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "isotp_config.h"
#include "isotp_defines.h"

/****************************************************************************/
/*								Typedefs									*/
/****************************************************************************/

/**
 * @brief ISO-TP 底层 CAN 发送函数
 *
 * @param id CAN 仲裁 ID
 * @param data 数据指针
 * @param len 数据长度
 * @return 0 成功，负值失败
 */
typedef int (*isotp_send_fn_t)(uint32_t id, const uint8_t *data, uint8_t len);

typedef void (*isotp_recv_cb_t)(uint8_t *data, uint16_t len);

typedef struct
{
    /* sender parameters */
    uint32_t send_arbitration_id;
    uint32_t send_current_id;
    /* message buffer */
    uint8_t* send_buffer;
    uint16_t send_buf_size;
    uint16_t send_size;
    uint16_t send_offset;
    /* multi-frame flags */
    uint8_t send_sn;
    uint16_t send_bs_remain;
    uint8_t send_st_min;
    uint8_t send_wtf_count;
    uint32_t send_timer_st;
    uint32_t send_timer_bs;
    int send_protocol_result;
    uint8_t send_status;

    /* receiver parameters */
    uint32_t receive_arbitration_id;
    /* message buffer */
    uint8_t* receive_buffer;
    uint16_t receive_buf_size;
    uint16_t receive_size;
    uint16_t receive_offset;
    /* multi-frame control */
    uint8_t receive_sn;
    uint8_t receive_bs_count;
    uint8_t receive_block_size;
    uint8_t receive_st_min;
    uint32_t receive_timer_cr;
    int receive_protocol_result;
    uint8_t receive_status;

    /* receive callback (NULL for polling mode) */
    isotp_recv_cb_t recv_cb;
} isotp_handle_t;

/****************************************************************************/
/*						Exported Functions								*/
/****************************************************************************/

/**
 * @brief 使用发送回调初始化 ISO-TP 模块
 *
 * @param send    CAN 发送函数（不可为 NULL）
 * @param get_ms  系统毫秒时钟函数（不可为 NULL，用于超时计时）
 * @param debug   调试输出函数（可为 NULL 关闭调试）
 * @return int    ISOTP_RET_OK 成功，ISOTP_RET_ERROR 失败
 */
int  isotp_init_with_send(isotp_send_fn_t send,
                          uint32_t (*get_ms)(void),
                          void (*debug)(const char *message, ...));

/**
 * @brief 反初始化 ISO-TP 模块，释放 port 层资源
 *
 * @return int ISOTP_RET_OK
 */
int  isotp_deinit(void);


/**
 * @brief 初始化 ISO-TP 句柄（使用外部缓冲区，支持多句柄并存）
 *
 * @param handle      ISO-TP 句柄指针
 * @param recvid      接收滤波 CAN ID
 * @param sendid      默认发送 CAN ID
 * @param send_buf    发送缓冲区（大小 >= ISOTP_BUF_SIZE）
 * @param send_size   发送缓冲区大小
 * @param recv_buf    接收缓冲区（大小 >= ISOTP_BUF_SIZE）
 * @param recv_size   接收缓冲区大小
 */
void isotp_init_handle(isotp_handle_t *handle, uint32_t recvid, uint32_t sendid,
                           uint8_t *send_buf, uint16_t send_size,
                           uint8_t *recv_buf, uint16_t recv_size);

/**
 * @brief 注册接收完成回调函数，设为 NULL 则切换为轮询模式
 *
 * @param handle ISO-TP 句柄指针
 * @param cb 回调函数指针，接收完成时被调用
 */
void isotp_register_recv_cb(isotp_handle_t *handle, isotp_recv_cb_t cb);

/**
 * @brief 将接收到的 CAN 帧送入 ISO-TP 接收状态机，由应用层在 CAN 接收循环中调用
 *
 * @param handle ISO-TP 句柄指针
 * @param id     CAN 帧仲裁 ID
 * @param data   CAN 帧载荷数据
 * @param len    数据长度
 */
void isotp_feed(isotp_handle_t *handle, uint32_t id, uint8_t *data, uint8_t len);

/**
 * @brief 轮询处理 ISO-TP 发送状态机与接收超时，需在主循环中周期调用
 *
 * @param handle ISO-TP 句柄指针
 */
void isotp_poll(isotp_handle_t *handle);

/**
 * @brief 使用句柄中默认 CAN ID 发送 ISO-TP 消息
 *
 * @param handle ISO-TP 句柄指针
 * @param payload 发送数据
 * @param size 数据长度
 * @return int ISOTP_RET_OK 成功，ISOTP_RET_ERROR 失败，ISOTP_RET_INPROGRESS 正在发送中，ISOTP_RET_OVERFLOW 数据过长
 */
int  isotp_send(isotp_handle_t *handle, const uint8_t payload[], uint16_t size);

/**
 * @brief 使用指定 CAN ID 发送 ISO-TP 消息，若当前有发送正在进行则返回 ISOTP_RET_INPROGRESS
 *
 * @param handle ISO-TP 句柄指针
 * @param id 目标 CAN 仲裁 ID
 * @param payload 发送数据
 * @param size 数据长度
 * @return int ISOTP_RET_OK 成功，ISOTP_RET_ERROR 失败，ISOTP_RET_INPROGRESS 正在发送中，ISOTP_RET_OVERFLOW 数据过长
 */
int  isotp_send_with_id(isotp_handle_t *handle, uint32_t id, const uint8_t payload[], uint16_t size);

/**
 * @brief 读取已接收完成的 ISO-TP 消息（轮询模式）
 *
 * @param handle ISO-TP 句柄指针
 * @param payload 接收缓冲区
 * @param payload_size 缓冲区大小
 * @param out_size 实际接收到的数据长度
 * @return int ISOTP_RET_OK 成功，ISOTP_RET_NO_DATA 无数据，ISOTP_RET_OVERFLOW 数据超出缓冲区，ISOTP_RET_ERROR 参数错误
 */
int  isotp_read(isotp_handle_t *handle, uint8_t *payload, const uint16_t payload_size, uint16_t *out_size);


#ifdef __cplusplus
}
#endif

#endif
