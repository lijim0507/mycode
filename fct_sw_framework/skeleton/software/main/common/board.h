#ifndef __BOARD_H
#define __BOARD_H

#include "driver/gpio.h"
#include "driver/uart.h"

#ifdef __cplusplus
extern "C"
{
#endif

/*
 * 板级引脚表模板：按本工装《硬件接线说明》填写，删掉用不到的单元。
 * 这里只放引脚和电气常量；采样周期、消抖时间写在各自 .c 里。
 * 引脚宏命名：DRV_<单元>_<用途>_GPIO。
 */

/* 指示 LED：通道数要和 test/drv_led.c 的引脚表一致，用不到的通路删掉即可 */
#define DRV_LED_CH_NUM 3U
#define DRV_LED1_GPIO GPIO_NUM_0 /* TODO: 按接线说明填写 */
#define DRV_LED2_GPIO GPIO_NUM_6 /* TODO */
#define DRV_LED3_GPIO GPIO_NUM_7 /* TODO */
#define DRV_LED_ACTIVE_LEVEL 1

/* 按键：起停键必有；判定键按本工装需求增删，并同步 drv_key_id_t */
#define DRV_KEY_OP_GPIO GPIO_NUM_1 /* TODO */
#define DRV_KEY_OP_ACTIVE_LEVEL 0

/* 产线结果两线：OK 为 L,H，NG 为 H,L，空闲 H,H */
#define DRV_LINE_SIG_OK_GPIO GPIO_NUM_2 /* TODO */
#define DRV_LINE_SIG_NG_GPIO GPIO_NUM_3 /* TODO */
#define DRV_LINE_SIG_IDLE_LEVEL 1

/* 上位机通信串口：#FCT 行协议，只发送不接收 */
#define DRV_FCT_UART_PORT UART_NUM_0
#define DRV_FCT_UART_TX_GPIO GPIO_NUM_4 /* TODO */
#define DRV_FCT_UART_RX_GPIO GPIO_NUM_5 /* TODO */
#define DRV_FCT_UART_BAUD_RATE 115200

#ifdef __cplusplus
}
#endif

#endif /* __BOARD_H */
