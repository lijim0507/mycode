/*
 * 本文件不属于 MultiButton 上游仓库，是为本仓库编写的 ESP-IDF 适配示例。
 * 上游：https://github.com/0x1abin/MultiButton  (commit 5848818, MIT)
 * 对比对象：modules/key  —— 引脚、长按时长、连发间隔均与 modules/key 当前配置对齐。
 */

/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "multi_button.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

#define DEMO_TAG                    "multi_button"

/* 与 modules/key/port/esp32_key_port.c 的引脚表保持一致，便于左右对比 */
#define DEMO_KEY_PIN_POWER          GPIO_NUM_0
#define DEMO_KEY_PIN_UP             GPIO_NUM_1
#define DEMO_KEY_PIN_DOWN           GPIO_NUM_2

#define DEMO_KEY_COUNT              3
#define DEMO_KEY_ACTIVE_LEVEL       0       /* 低有效，内部上拉 */

/* multi_button.h 的 TICKS_INTERVAL 默认 5ms，button_ticks() 必须按此周期调用 */
#define DEMO_TICK_MS                TICKS_INTERVAL

/*
 * MultiButton 的 LONG_TICKS 是编译期全局量（1000ms），单键想更长只能靠数
 * BTN_LONG_PRESS_HOLD 补偿：POWER 要 3000ms，还差 2000ms / 5ms = 400 tick。
 */
#define DEMO_POWER_LONG_EXTRA_MS    2000
#define DEMO_POWER_LONG_TICKS       (DEMO_POWER_LONG_EXTRA_MS / DEMO_TICK_MS)

/* 按住连发间隔，对应 modules/key 配置表里的 repeat_interval_ms = 150 */
#define DEMO_REPEAT_MS              150
#define DEMO_REPEAT_TICKS           (DEMO_REPEAT_MS / DEMO_TICK_MS)

/* 置 1 改为轮询方式：不注册回调，由任务读 button_get_event() */
#define DEMO_USE_POLLING            0

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief  示例按键对象
 * @note   把 Button 与“应用侧补偿”状态放在一起，作为 user_data 传给回调。
 *         这几个字段正是 modules/key 内置、而 MultiButton 交给应用自己做的部分。
 */
typedef struct
{
    Button       btn;
    const char  *name;              /* 打印用名字                         */
    uint16_t     hold_ticks;        /* LONG_PRESS_HOLD 已累计的 tick 数    */
    uint16_t     hold_target;       /* 0 = 该键不处理 HOLD；否则触发门限   */
    ButtonEvent  last_event;        /* 轮询模式下上次读到的事件            */
    uint8_t      hold_once;         /* 1 = 只触发一次（POWER 的 3s 长按）  */
    uint8_t      hold_fired;        /* 本次按压内已经触发过                */
} demo_key_t;

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

static void    demo_key_gpio_init(void);
static uint8_t demo_key_read(uint8_t button_id);
static void    demo_key_init(demo_key_t *key, const char *name, uint8_t id,
                             uint16_t hold_target, uint8_t hold_once);
#if !DEMO_USE_POLLING
static void    demo_key_on_press_down(Button *handle, void *user_data);
static void    demo_key_on_press_up(Button *handle, void *user_data);
static void    demo_key_on_press_repeat(Button *handle, void *user_data);
static void    demo_key_on_single_click(Button *handle, void *user_data);
static void    demo_key_on_double_click(Button *handle, void *user_data);
static void    demo_key_on_long_start(Button *handle, void *user_data);
static void    demo_key_on_long_hold(Button *handle, void *user_data);
#endif
static void    demo_key_tick_cb(void *arg);
static void    demo_key_tick_init(void);
#if DEMO_USE_POLLING
static void    demo_key_poll_task(void *arg);
#endif

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

static const gpio_num_t g_key_pins[DEMO_KEY_COUNT] =
{
    DEMO_KEY_PIN_POWER,
    DEMO_KEY_PIN_UP,
    DEMO_KEY_PIN_DOWN,
};

static demo_key_t g_key_power;
static demo_key_t g_key_up;
static demo_key_t g_key_down;

static esp_timer_handle_t g_tick_timer;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  示例入口：三个按键 + 5ms 时基
 * @note   对比 modules/key：这边没有 key_init()/key_scan()，初始化散在
 *         button_init/button_attach/button_start 三步，扫描由 button_ticks()
 *         驱动，且必须先手动配好 GPIO。
 */
void app_main(void)
{
    demo_key_gpio_init();

    demo_key_init(&g_key_power, "PWR", 0, DEMO_POWER_LONG_TICKS, 1);
    demo_key_init(&g_key_up,    "UP",  1, DEMO_REPEAT_TICKS,     0);
    demo_key_init(&g_key_down,  "DOWN", 2, DEMO_REPEAT_TICKS,    0);

    demo_key_tick_init();

    ESP_LOGI(DEMO_TAG, "started: %u keys, tick = %u ms", (unsigned)DEMO_KEY_COUNT,
             (unsigned)DEMO_TICK_MS);

#if DEMO_USE_POLLING
    xTaskCreate(demo_key_poll_task, "key_poll", 3072, NULL, 5, NULL);
#endif
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief  配置三个按键引脚为输入带上拉
 */
static void demo_key_gpio_init(void)
{
    uint32_t i;

    for (i = 0; i < DEMO_KEY_COUNT; i++)
    {
        gpio_config_t io_conf = {0};

        io_conf.pin_bit_mask = (1ULL << g_key_pins[i]);
        io_conf.mode         = GPIO_MODE_INPUT;
        io_conf.pull_up_en   = (DEMO_KEY_ACTIVE_LEVEL == 0) ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE;
        io_conf.pull_down_en = (DEMO_KEY_ACTIVE_LEVEL == 0) ? GPIO_PULLDOWN_DISABLE : GPIO_PULLDOWN_ENABLE;
        io_conf.intr_type    = GPIO_INTR_DISABLE;

        ESP_ERROR_CHECK(gpio_config(&io_conf));
    }
}

/**
 * @brief  读按键原始电平
 * @param  button_id 按键编号，即 button_init() 传入的 id
 * @return 0: 低电平, 1: 高电平（未归一化，比较由库内按 active_level 完成）
 */
static uint8_t demo_key_read(uint8_t button_id)
{
    if (button_id >= DEMO_KEY_COUNT)
    {
        return 1;
    }

    return (uint8_t)gpio_get_level(g_key_pins[button_id]);
}

/**
 * @brief  初始化一个按键并注册事件回调
 * @param  key         示例按键对象
 * @param  name        打印用名字
 * @param  id          button_id，与 demo_key_read() 的引脚表下标对应
 * @param  hold_target HOLD 触发门限（tick），0 表示不处理 HOLD
 * @param  hold_once   1 = 只触发一次，0 = 每 hold_target 个 tick 触发一次
 */
static void demo_key_init(demo_key_t *key, const char *name, uint8_t id,
                          uint16_t hold_target, uint8_t hold_once)
{
    key->name        = name;
    key->hold_ticks  = 0;
    key->hold_target = hold_target;
    key->hold_once   = hold_once;
    key->hold_fired  = 0;
    key->last_event  = BTN_NONE_PRESS;

    button_init(&key->btn, demo_key_read, DEMO_KEY_ACTIVE_LEVEL, id);

#if !DEMO_USE_POLLING
    /* 与 modules/key 的差异：事件在这里按类型分别注册，回调里不需要再 switch 事件 */
    button_attach(&key->btn, BTN_PRESS_DOWN,       demo_key_on_press_down,   key);
    button_attach(&key->btn, BTN_PRESS_UP,         demo_key_on_press_up,     key);
    button_attach(&key->btn, BTN_PRESS_REPEAT,     demo_key_on_press_repeat, key);
    button_attach(&key->btn, BTN_SINGLE_CLICK,     demo_key_on_single_click, key);
    button_attach(&key->btn, BTN_DOUBLE_CLICK,     demo_key_on_double_click, key);
    button_attach(&key->btn, BTN_LONG_PRESS_START, demo_key_on_long_start,   key);
    button_attach(&key->btn, BTN_LONG_PRESS_HOLD,  demo_key_on_long_hold,    key);
#endif

    if (button_start(&key->btn) != 0)
    {
        ESP_LOGE(DEMO_TAG, "%s: button_start failed", name);
    }
}

#if !DEMO_USE_POLLING
/**
 * @brief  按下回调
 * @param  handle    按钮句柄
 * @param  user_data 注册时传入的 demo_key_t
 */
static void demo_key_on_press_down(Button *handle, void *user_data)
{
    demo_key_t *key = (demo_key_t *)user_data;

    (void)handle;

    key->hold_ticks = 0;
    key->hold_fired = 0;

    ESP_LOGI(DEMO_TAG, "%-4s PRESS_DOWN", key->name);
}

/**
 * @brief  松开回调
 * @param  handle    按钮句柄
 * @param  user_data 注册时传入的 demo_key_t
 */
static void demo_key_on_press_up(Button *handle, void *user_data)
{
    demo_key_t *key = (demo_key_t *)user_data;

    (void)handle;

    ESP_LOGI(DEMO_TAG, "%-4s PRESS_UP (repeat=%u)", key->name,
             (unsigned)button_get_repeat_count(&key->btn));
}

/**
 * @brief  连击回调：连续按下的第 2 次及以后
 * @param  handle    按钮句柄
 * @param  user_data 注册时传入的 demo_key_t
 */
static void demo_key_on_press_repeat(Button *handle, void *user_data)
{
    demo_key_t *key = (demo_key_t *)user_data;

    (void)handle;

    ESP_LOGI(DEMO_TAG, "%-4s PRESS_REPEAT (repeat=%u)", key->name,
             (unsigned)button_get_repeat_count(&key->btn));
}

/**
 * @brief  单击回调
 * @param  handle    按钮句柄
 * @param  user_data 注册时传入的 demo_key_t
 */
static void demo_key_on_single_click(Button *handle, void *user_data)
{
    demo_key_t *key = (demo_key_t *)user_data;

    (void)handle;

    ESP_LOGI(DEMO_TAG, "%-4s SINGLE_CLICK", key->name);
}

/**
 * @brief  双击回调
 * @param  handle    按钮句柄
 * @param  user_data 注册时传入的 demo_key_t
 */
static void demo_key_on_double_click(Button *handle, void *user_data)
{
    demo_key_t *key = (demo_key_t *)user_data;

    (void)handle;

    ESP_LOGI(DEMO_TAG, "%-4s DOUBLE_CLICK", key->name);
}

/**
 * @brief  长按起始回调（全局 1000ms）
 * @param  handle    按钮句柄
 * @param  user_data 注册时传入的 demo_key_t
 */
static void demo_key_on_long_start(Button *handle, void *user_data)
{
    demo_key_t *key = (demo_key_t *)user_data;

    (void)handle;

    key->hold_ticks = 0;

    ESP_LOGI(DEMO_TAG, "%-4s LONG_PRESS_START", key->name);
}

/**
 * @brief  长按保持回调，把“每 5ms 一次”的 HOLD 转成单键长按时长与连发
 * @param  handle    按钮句柄
 * @param  user_data 注册时传入的 demo_key_t
 * @note   handle->ticks 是本次按压累计的 tick 数，可直接当作“已按住多久”打印。
 */
static void demo_key_on_long_hold(Button *handle, void *user_data)
{
    demo_key_t *key = (demo_key_t *)user_data;

    if (key->hold_target == 0U)
    {
        return;
    }

    if (key->hold_once && key->hold_fired)
    {
        return;
    }

    key->hold_ticks++;
    if (key->hold_ticks < key->hold_target)
    {
        return;
    }

    key->hold_ticks = 0;
    key->hold_fired = 1;

    ESP_LOGI(DEMO_TAG, "%-4s HOLD (held %u ms)", key->name,
             (unsigned)(handle->ticks * DEMO_TICK_MS));
}
#endif

/**
 * @brief  5ms 定时回调，驱动按键状态机
 * @param  arg 未使用
 * @note   回调在 esp_timer 任务上下文执行，不在 ISR 里，可以直接打日志；
 *         若改用 FreeRTOS 定时器或中断，ESP_LOGx 需换成 ISR 安全形式。
 */
static void demo_key_tick_cb(void *arg)
{
    (void)arg;

    button_ticks();
}

/**
 * @brief  创建 5ms 周期定时器
 */
static void demo_key_tick_init(void)
{
    const esp_timer_create_args_t args =
    {
        .callback = demo_key_tick_cb,
        .arg      = NULL,
        .name     = "multi_button_tick",
    };

    ESP_ERROR_CHECK(esp_timer_create(&args, &g_tick_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(g_tick_timer, (uint64_t)DEMO_TICK_MS * 1000ULL));
}

#if DEMO_USE_POLLING
/**
 * @brief  轮询方式示例：不注册回调，任务里比较最近事件
 * @param  arg 未使用
 * @note   button_get_event() 只读不清，因此必须自己记录上次读到的事件，
 *         否则同一个事件会被重复处理。
 */
static void demo_key_poll_task(void *arg)
{
    demo_key_t *keys[DEMO_KEY_COUNT] = { &g_key_power, &g_key_up, &g_key_down };
    uint32_t    i;

    (void)arg;

    for (;;)
    {
        for (i = 0; i < DEMO_KEY_COUNT; i++)
        {
            ButtonEvent event = button_get_event(&keys[i]->btn);

            if (event == keys[i]->last_event)
            {
                continue;
            }

            keys[i]->last_event = event;
            ESP_LOGI(DEMO_TAG, "%-4s poll event %d", keys[i]->name, (int)event);
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
#endif

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
