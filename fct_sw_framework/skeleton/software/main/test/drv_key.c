#include "driver/gpio.h"

#include "common/board.h"

#include "drv_key.h"

/** 按键消抖确认时间，单位：毫秒 */
#define DRV_KEY_DEBOUNCE_MS 30U
/** 按键采样周期，单位：毫秒，必须与调用方的调用周期一致 */
#define DRV_KEY_SAMPLE_PERIOD_MS 10U
/** 消抖所需连续不一致采样次数 */
#define DRV_KEY_DEBOUNCE_SAMPLES (DRV_KEY_DEBOUNCE_MS / DRV_KEY_SAMPLE_PERIOD_MS)

/** 各键引脚，下标为 drv_key_id_t */
static const gpio_num_t g_key_gpio_map[DRV_KEY_ID_COUNT] = {
    [DRV_KEY_ID_OP] = DRV_KEY_OP_GPIO,
};

/** 各键按下时的有效电平，下标为 drv_key_id_t */
static const uint32_t g_key_active_level[DRV_KEY_ID_COUNT] = {
    [DRV_KEY_ID_OP] = DRV_KEY_OP_ACTIVE_LEVEL,
};

/** 各键消抖后的稳定状态，true 表示按下 */
static bool g_key_stable[DRV_KEY_ID_COUNT];
/** 各键电平与稳定状态不一致的连续采样计数 */
static uint32_t g_key_unstable_count[DRV_KEY_ID_COUNT];
/** 各键本拍是否产生按下边沿 */
static bool g_key_rising[DRV_KEY_ID_COUNT];

/**
 * @brief 配置单个按键 GPIO：输入、内部上拉
 *
 * @param gpio 按键引脚编号
 * @return 0 成功；负值失败
 */
static int32_t drv_key_init_gpio(gpio_num_t gpio)
{
    const gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << gpio,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    if (gpio_config(&io_conf) != ESP_OK)
    {
        return -1;
    }

    return 0;
}

int32_t drv_key_init(void)
{
    uint32_t key_index;

    for (key_index = 0U; key_index < (uint32_t)DRV_KEY_ID_COUNT; key_index++)
    {
        if (drv_key_init_gpio(g_key_gpio_map[key_index]) != 0)
        {
            return -1;
        }

        g_key_stable[key_index] = false;
        g_key_unstable_count[key_index] = 0U;
        g_key_rising[key_index] = false;
    }

    return 0;
}

void drv_key_poll(void)
{
    uint32_t key_index;

    for (key_index = 0U; key_index < (uint32_t)DRV_KEY_ID_COUNT; key_index++)
    {
        const bool raw_pressed =
            ((uint32_t)gpio_get_level(g_key_gpio_map[key_index]) == g_key_active_level[key_index]);

        /* 边沿只在本拍有效，每次采样先清掉 */
        g_key_rising[key_index] = false;

        if (raw_pressed == g_key_stable[key_index])
        {
            /* 与稳定状态一致：抖动计数清零，不会跨拍累积 */
            g_key_unstable_count[key_index] = 0U;
            continue;
        }

        g_key_unstable_count[key_index]++;
        if (g_key_unstable_count[key_index] < DRV_KEY_DEBOUNCE_SAMPLES)
        {
            /* 还在确认中，本拍沿用旧状态 */
            continue;
        }

        g_key_unstable_count[key_index] = 0U;
        g_key_stable[key_index] = raw_pressed;

        if (raw_pressed)
        {
            g_key_rising[key_index] = true;
        }
    }
}

bool drv_key_rising(drv_key_id_t key)
{
    if ((uint32_t)key >= (uint32_t)DRV_KEY_ID_COUNT)
    {
        return false;
    }

    return g_key_rising[key];
}
