#ifndef __UDS_H_
#define __UDS_H_

/****************************************************************************/
/*								Includes									*/
/****************************************************************************/
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*								Macros										*/
/****************************************************************************/

/****************************************************************************/
/*								Typedefs									*/
/****************************************************************************/

typedef enum
{
    UDS_SESSION_DEFAULT     = 0x01,
    UDS_SESSION_PROGRAMMING = 0x02,
    UDS_SESSION_EXTENDED    = 0x03,
} uds_session_t;

typedef enum
{
    UDS_SEC_LEVEL_LOCKED = 0x00,
    UDS_SEC_LEVEL_1      = 0x01,
    UDS_SEC_LEVEL_2      = 0x02,
} uds_security_level_t;

typedef struct
{
    uint32_t request_id;
    uint32_t response_id;
} uds_port_config_t;

typedef struct
{
    uint32_t request_can_id;
    uint32_t response_can_id;
    void   (*comm_control)(uint8_t sub_func, uint8_t comm_type);
} uds_config_t;

/****************************************************************************/
/*						Exported Functions								*/
/****************************************************************************/

/**
 * @brief 初始化 UDS 层，包括 ISO-TP 初始化、句柄配置和回调注册
 *
 * @param config UDS 配置参数指针
 * @return int 0 表示成功，负值表示失败
 */
int  uds_init(const uds_config_t *config);

/**
 * @brief 反初始化 UDS 层，释放 ISO-TP 资源
 */
void uds_deinit(void);


/**
 * @brief 将接收到的 CAN 帧送入 UDS 诊断接收处理，由应用层在 CAN 接收循环中调用
 *
 * @param id   CAN 帧仲裁 ID
 * @param data CAN 帧载荷数据
 * @param len  数据长度
 */
void uds_feed_can_message(uint32_t id, const uint8_t *data, uint8_t len);

/**
 * @brief 处理 UDS 请求，在收到完整 ISO-TP 数据后由主循环调用
 *
 * 检查是否有请求标志，若有则解析 SID、查 Commands_Table、
 * 调用对应 handler，并发送响应。
 */
void uds_poll(void);

/**
 * @brief 通过 ISO-TP 发送 UDS 响应数据
 *
 * @param data 数据指针
 * @param len  数据长度
 */
void uds_send_response(const uint8_t *data, uint16_t len);

/**
 * @brief 发送 UDS 负响应 (Negative Response)
 *
 * @param sid      服务 ID
 * @param nrc_code NRC 错误码
 */
void uds_send_negative_response(uint8_t sid, uint8_t nrc_code);

/**
 * @brief 获取当前诊断会话状态
 *
 * @return uds_session_t 当前会话
 */
uds_session_t        uds_get_session(void);

/**
 * @brief 获取当前安全访问等级
 *
 * @return uds_security_level_t 当前安全等级
 */
uds_security_level_t uds_get_security_level(void);

/**
 * @brief 设置诊断会话状态
 *
 * @param session 目标会话
 */
void                 uds_set_session(uds_session_t session);

/**
 * @brief 设置安全访问等级
 *
 * @param level 目标安全等级
 */
void                 uds_set_security_level(uds_security_level_t level);

/**
 * @brief 复位刷写状态机到 IDLE
 */
void uds_flash_reset_state(void);

/**
 * @brief 通过 ISO-TP 发送 UDS 消息
 *
 * @param data 数据指针
 * @param len  数据长度
 * @return int ISOTP_RET_OK 成功，ISOTP_RET_INPROGRESS 发送中，ISOTP_RET_OVERFLOW 过长
 */
int  uds_send(const uint8_t *data, uint16_t len);

/**
 * @brief 读取 ISO-TP 接收到的消息（轮询模式）
 *
 * @param buf      接收缓冲区
 * @param buf_size 缓冲区大小
 * @param out_len  实际接收长度
 * @return int ISOTP_RET_OK 有数据，ISOTP_RET_NO_DATA 无数据
 */
int  uds_read(uint8_t *buf, uint16_t buf_size, uint16_t *out_len);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*								EOF											*/
/****************************************************************************/
