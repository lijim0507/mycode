#ifndef __DRV_LED_H
#define __DRV_LED_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief 初始化指示 LED 并全部熄灭
 *
 * @return 0 成功；负值失败
 */
int32_t drv_led_init(void);

/**
 * @brief 点亮或熄灭指定通道的指示 LED
 *
 * @param channel 通道号，0 ~ (DRV_LED_CH_NUM - 1)
 * @param on true 点亮；false 熄灭
 *
 * @note 通道越界直接忽略；有效电平见 common/board.h 的 DRV_LED_ACTIVE_LEVEL。
 */
void drv_led_set(uint32_t channel, bool on);

/**
 * @brief 熄灭全部指示 LED
 */
void drv_led_clear(void);

#ifdef __cplusplus
}
#endif

#endif /* __DRV_LED_H */
