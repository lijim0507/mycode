/****************************************************************************/
/*								Includes									*/
/****************************************************************************/
#include "foc_port.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>

#include "driver/ledc.h"

/****************************************************************************/
/*								Macros										*/
/****************************************************************************/
/* 三相 PWM 引脚，可编译选项覆盖 */
#ifndef FOC_ESP32_GPIO_A
#define FOC_ESP32_GPIO_A            (25)
#endif
#ifndef FOC_ESP32_GPIO_B
#define FOC_ESP32_GPIO_B            (26)
#endif
#ifndef FOC_ESP32_GPIO_C
#define FOC_ESP32_GPIO_C            (27)
#endif
/* PWM 载波频率（Hz），默认 20 kHz */
#ifndef FOC_ESP32_PWM_FREQ_HZ
#define FOC_ESP32_PWM_FREQ_HZ       (20000)
#endif
/* PWM 分辨率位数；11 位时 20 kHz 只需 40.96 MHz，低于 APB 80 MHz */
#ifndef FOC_ESP32_PWM_DUTY_BITS
#define FOC_ESP32_PWM_DUTY_BITS     (11)
#endif
/* ESP32 系列 APB 时钟（Hz），用于编译期检查频率与分辨率组合 */
#ifndef FOC_ESP32_APB_CLK_HZ
#define FOC_ESP32_APB_CLK_HZ        (80000000UL)
#endif

#define FOC_ESP32_MODE              LEDC_LOW_SPEED_MODE
#define FOC_ESP32_DUTY_RES          ((ledc_timer_bit_t)FOC_ESP32_PWM_DUTY_BITS)
#define FOC_ESP32_MAX_DUTY          ((1U << FOC_ESP32_PWM_DUTY_BITS) - 1U)
#define FOC_ESP32_CH_NUM            (3U)

/* LEDC 要求频率 × 2^分辨率 不超过时钟源频率，否则无法输出标称波形 */
#if (FOC_ESP32_PWM_DUTY_BITS < 1) || (FOC_ESP32_PWM_DUTY_BITS > 20)
#error "FOC_ESP32_PWM_DUTY_BITS 必须在 1~20 之间"
#endif
#if (FOC_ESP32_PWM_FREQ_HZ * (1ULL << FOC_ESP32_PWM_DUTY_BITS)) > FOC_ESP32_APB_CLK_HZ
#error "FOC_ESP32_PWM_FREQ_HZ × 2^FOC_ESP32_PWM_DUTY_BITS 超出 APB 时钟，请降低频率或分辨率"
#endif

/****************************************************************************/
/*								Typedefs									*/
/****************************************************************************/

/* LEDC 运行时状态 */
typedef struct
{
    bool    initialized;    /**< 定时器与三路通道均配置成功 */
    bool    enabled;        /**< 桥臂输出是否使能 */
    uint8_t gpio[3];        /**< A/B/C 三相 PWM 引脚 */
} foc_esp32_ctx_t;

/****************************************************************************/
/*						Prototypes Of Local Functions						*/
/****************************************************************************/
static int      esp32_foc_init(void);
static void     esp32_foc_write_duty_abc(float duty_a, float duty_b, float duty_c);
static void     esp32_foc_write_duty(uint8_t channel, float duty_cycle);
static int      esp32_foc_enable(bool enable);
static int      esp32_foc_deinit(void);
static int      esp32_foc_configure_channels(void);
static uint32_t esp32_foc_duty_to_counts(float duty);

/****************************************************************************/
/*							Global Variables								*/
/****************************************************************************/
/* LEDC 运行时状态 */
static foc_esp32_ctx_t g_foc_ctx;

/****************************************************************************/
/*							Exported Functions    						    */
/****************************************************************************/

/**
 * @brief  获取 ESP32 LEDC 平台的 FOC 驱动表
 * @return 指向静态 const 驱动表的指针
 */
const foc_driver_t *foc_port_get_driver(void)
{
    static const foc_driver_t driver = {
        .init            = esp32_foc_init,
        .write_duty_abc  = esp32_foc_write_duty_abc,
        .write_duty      = esp32_foc_write_duty,
        .enable          = esp32_foc_enable,
        .set_deadtime_ns = NULL,
        .deinit          = esp32_foc_deinit,
    };

    return &driver;
}

/****************************************************************************/
/*							Static Functions    						    */
/****************************************************************************/

/**
 * @brief  按当前引脚配置初始化三路 LEDC 通道
 * @return 0: 成功, -2: 通道配置失败
 */
static int esp32_foc_configure_channels(void)
{
    ledc_channel_config_t channel_cfg[FOC_ESP32_CH_NUM] = {
        {.gpio_num = g_foc_ctx.gpio[0], .speed_mode = FOC_ESP32_MODE,
         .channel = LEDC_CHANNEL_0, .timer_sel = LEDC_TIMER_0,
         .duty = 0, .hpoint = 0},
        {.gpio_num = g_foc_ctx.gpio[1], .speed_mode = FOC_ESP32_MODE,
         .channel = LEDC_CHANNEL_1, .timer_sel = LEDC_TIMER_0,
         .duty = 0, .hpoint = 0},
        {.gpio_num = g_foc_ctx.gpio[2], .speed_mode = FOC_ESP32_MODE,
         .channel = LEDC_CHANNEL_2, .timer_sel = LEDC_TIMER_0,
         .duty = 0, .hpoint = 0},
    };
    uint32_t i;

    for (i = 0; i < FOC_ESP32_CH_NUM; i++)
    {
        if (ledc_channel_config(&channel_cfg[i]) != ESP_OK)
        {
            return -2;
        }
    }

    return 0;
}

/**
 * @brief  初始化 LEDC 定时器与三路 PWM 通道
 * @return 0: 成功, -1: LEDC 定时器配置失败, -2: 通道配置失败
 * @note   三路通道共用 LEDC_TIMER_0，默认 20 kHz、11 位分辨率。
 *         13 位 + 20 kHz 需要 163.84 MHz，超出 80 MHz APB，故默认使用 11 位。
 */
static int esp32_foc_init(void)
{
    ledc_timer_config_t timer_cfg = {
        .speed_mode      = FOC_ESP32_MODE,
        .duty_resolution = FOC_ESP32_DUTY_RES,
        .timer_num       = LEDC_TIMER_0,
        .freq_hz         = FOC_ESP32_PWM_FREQ_HZ,
        .clk_cfg         = LEDC_AUTO_CLK,
    };
    uint32_t i;

    if (ledc_timer_config(&timer_cfg) != ESP_OK)
    {
        return -1;
    }

    g_foc_ctx.gpio[0] = (uint8_t)FOC_ESP32_GPIO_A;
    g_foc_ctx.gpio[1] = (uint8_t)FOC_ESP32_GPIO_B;
    g_foc_ctx.gpio[2] = (uint8_t)FOC_ESP32_GPIO_C;

    if (esp32_foc_configure_channels() != 0)
    {
        for (i = 0; i < FOC_ESP32_CH_NUM; i++)
        {
            (void)ledc_stop(FOC_ESP32_MODE, (ledc_channel_t)i, 0);
        }
        ledc_timer_rst(FOC_ESP32_MODE, LEDC_TIMER_0);
        return -2;
    }

    g_foc_ctx.initialized = true;
    g_foc_ctx.enabled     = true;
    return 0;
}

/**
 * @brief  一次性更新三相占空比
 * @param  duty_a A 相占空比，0.0f ~ 1.0f
 * @param  duty_b B 相占空比，0.0f ~ 1.0f
 * @param  duty_c C 相占空比，0.0f ~ 1.0f
 * @note   先写三路占空比寄存器，再统一 update，尽量缩小三相更新时差；
 *         LEDC 无法做到硬件级同周期锁存，需要严格同步时应改用 MCPWM port。
 */
static void esp32_foc_write_duty_abc(float duty_a, float duty_b, float duty_c)
{
    uint32_t duty[FOC_ESP32_CH_NUM];
    uint32_t i;

    if (!g_foc_ctx.initialized || !g_foc_ctx.enabled)
    {
        return;
    }

    duty[0] = esp32_foc_duty_to_counts(duty_a);
    duty[1] = esp32_foc_duty_to_counts(duty_b);
    duty[2] = esp32_foc_duty_to_counts(duty_c);

    for (i = 0; i < FOC_ESP32_CH_NUM; i++)
    {
        (void)ledc_set_duty(FOC_ESP32_MODE, (ledc_channel_t)i, duty[i]);
    }
    for (i = 0; i < FOC_ESP32_CH_NUM; i++)
    {
        (void)ledc_update_duty(FOC_ESP32_MODE, (ledc_channel_t)i);
    }
}

/**
 * @brief  更新指定通道的 PWM 占空比
 * @param  channel    通道号 0/1/2，分别对应 A/B/C 相
 * @param  duty_cycle 占空比，0.0f ~ 1.0f
 * @note   未初始化、输出未使能或通道越界时直接返回；内部自行钳位。
 */
static void esp32_foc_write_duty(uint8_t channel, float duty_cycle)
{
    uint32_t duty;

    if (!g_foc_ctx.initialized || !g_foc_ctx.enabled || channel >= FOC_ESP32_CH_NUM)
    {
        return;
    }

    duty = esp32_foc_duty_to_counts(duty_cycle);

    (void)ledc_set_duty(FOC_ESP32_MODE, (ledc_channel_t)channel, duty);
    (void)ledc_update_duty(FOC_ESP32_MODE, (ledc_channel_t)channel);
}

/**
 * @brief  使能或关闭三相 PWM 输出
 * @param  enable true: 重新配置通道并输出, false: 停止三路输出
 * @return 0: 成功, -1: 模块未初始化, -2: 恢复通道配置失败
 * @note   停止时三路输出低电平，外部驱动电路需保证该状态不会导致直通。
 */
static int esp32_foc_enable(bool enable)
{
    uint32_t i;

    if (!g_foc_ctx.initialized)
    {
        return -1;
    }

    if (!enable)
    {
        for (i = 0; i < FOC_ESP32_CH_NUM; i++)
        {
            (void)ledc_stop(FOC_ESP32_MODE, (ledc_channel_t)i, 0);
        }
        g_foc_ctx.enabled = false;
        return 0;
    }

    if (esp32_foc_configure_channels() != 0)
    {
        return -2;
    }

    g_foc_ctx.enabled = true;
    return 0;
}

/**
 * @brief  停止三路 PWM 输出并复位初始化状态
 * @return 0: 成功（未初始化时也返回 0）
 */
static int esp32_foc_deinit(void)
{
    uint32_t i;

    if (!g_foc_ctx.initialized)
    {
        return 0;
    }

    for (i = 0; i < FOC_ESP32_CH_NUM; i++)
    {
        (void)ledc_stop(FOC_ESP32_MODE, (ledc_channel_t)i, 0);
    }
    ledc_timer_rst(FOC_ESP32_MODE, LEDC_TIMER_0);

    g_foc_ctx.initialized = false;
    g_foc_ctx.enabled     = false;
    return 0;
}

/**
 * @brief  将 0.0f ~ 1.0f 的占空比换算为 LEDC 计数值
 * @param  duty 占空比
 * @return 计数值，范围 0 ~ FOC_ESP32_MAX_DUTY
 */
static uint32_t esp32_foc_duty_to_counts(float duty)
{
    if (!isfinite(duty))
    {
        duty = 0.0f;
    }
    if (duty < 0.0f)
    {
        duty = 0.0f;
    }
    if (duty > 1.0f)
    {
        duty = 1.0f;
    }

    return (uint32_t)(duty * (float)FOC_ESP32_MAX_DUTY + 0.5f);
}

/****************************************************************************/
/*								EOF											*/
/****************************************************************************/
