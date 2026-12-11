#include "driver/gpio.h"

#include "common/board.h"

#include "drv_led.h"

/** 三路指示 LED 引脚，下标即通道号；通道数改 common/board.h 的 DRV_LED_CH_NUM */
static const gpio_num_t g_led_gpio_map[DRV_LED_CH_NUM] = {
    DRV_LED1_GPIO,
    DRV_LED2_GPIO,
    DRV_LED3_GPIO,
};

int32_t drv_led_init(void)
{
    uint32_t channel;

    for (channel = 0U; channel < DRV_LED_CH_NUM; channel++)
    {
        const gpio_config_t config = {
            .pin_bit_mask = 1ULL << g_led_gpio_map[channel],
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };

        if (gpio_config(&config) != ESP_OK)
        {
            return -1;
        }

        /* 上电先全灭，等测试流程点亮 */
        gpio_set_level(g_led_gpio_map[channel], (DRV_LED_ACTIVE_LEVEL == 1) ? 0 : 1);
    }

    return 0;
}

void drv_led_set(uint32_t channel, bool on)
{
    int32_t level;

    if (channel >= DRV_LED_CH_NUM)
    {
        return;
    }

    level = on ? DRV_LED_ACTIVE_LEVEL : ((DRV_LED_ACTIVE_LEVEL == 1) ? 0 : 1);
    gpio_set_level(g_led_gpio_map[channel], level);
}

void drv_led_clear(void)
{
    uint32_t channel;

    for (channel = 0U; channel < DRV_LED_CH_NUM; channel++)
    {
        drv_led_set(channel, false);
    }
}
