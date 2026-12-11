#ifndef __DRV_FCT_H
#define __DRV_FCT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief 初始化上位机通信串口
 *
 * 只发送不收：#FCT 是行协议，串口号、引脚和波特率见 common/board.h 的
 * DRV_FCT_UART_* 宏。本串口专供上位机，ESP_LOG 已改到 USB-Serial-JTAG，
 * 两路互不干扰。
 *
 * @return 0 成功；-1 串口参数配置失败；-2 引脚设置失败；-3 驱动安装失败
 */
int32_t drv_fct_init(void);

/**
 * @brief 反初始化上位机通信串口
 *
 * @return 0 成功
 */
int32_t drv_fct_deinit(void);

/**
 * @brief 发送一帧完整报文
 *
 * @param p_data 报文字节，含行尾 CRLF
 * @param len 报文长度，单位：字节
 * @return 0 成功；-1 未初始化或参数非法；-2 写入长度不完整
 */
int32_t drv_fct_send(const uint8_t *p_data, uint32_t len);

#ifdef __cplusplus
}
#endif

#endif /* __DRV_FCT_H */
