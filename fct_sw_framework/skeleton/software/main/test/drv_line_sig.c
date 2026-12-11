#include "driver/gpio.h"

#include "common/board.h"

#include "drv_line_sig.h"

/** 产线结果线数量：OK、NG 两路 */
#define DRV_LINE_SIG_CH_NUM 2U

/** 两线引脚，顺序与 drv_line_sig_set_result() 的语义一致 */
static const gpio_num_t g_line_gpio_map[DRV_LINE_SIG_CH_NUM] = {
    DRV_LINE_SIG_OK_GPIO,
    DRV_LINE_SIG_NG_GPIO,
};

int32_t drv_line_sig_init(void)
{
    uint32_t channel;

    for (channel = 0U; channel < DRV_LINE_SIG_CH_NUM; channel++)
    {
        const gpio_config_t config = {
            .pin_bit_mask = 1ULL << g_line_gpio_map[channel],
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };

        if (gpio_config(&config) != ESP_OK)
        {
            return -1;
        }

        /* 初始 H,H：未判定状态 */
        gpio_set_level(g_line_gpio_map[channel], DRV_LINE_SIG_IDLE_LEVEL);
    }

    return 0;
}

void drv_line_sig_set_result(bool pass)
{
    /* OK 为 L,H，NG 为 H,L：两线互斥低有效，判定后保持到本轮结束 */
    gpio_set_level(DRV_LINE_SIG_OK_GPIO, pass ? 0 : 1);
    gpio_set_level(DRV_LINE_SIG_NG_GPIO, pass ? 1 : 0);
}

void drv_line_sig_set_idle(void)
{
    /* 回 H,H：本轮结论已撤销，产线系统据此知道当前没有有效结果 */
    gpio_set_level(DRV_LINE_SIG_OK_GPIO, DRV_LINE_SIG_IDLE_LEVEL);
    gpio_set_level(DRV_LINE_SIG_NG_GPIO, DRV_LINE_SIG_IDLE_LEVEL);
}
