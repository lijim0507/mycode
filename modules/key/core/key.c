/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "key_internal.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

static void key_filter_process(key_t *key, uint32_t delta);

/****************************************************************************/
/*                         配置表（按键逻辑参数）                            */
/****************************************************************************/

/*
 * 每行一个按键，下标即 key_id_t，顺序无关：
 *   漏写某行 -> 该按键全部取默认值；
 *   写重复下标 -> 编译期报错；
 *   时间参数填 0 -> 取 key.h 中的 KEY_DEFAULT_*。
 * 本表只放与硬件无关的参数，引脚与极性配置见 port/<platform>_key_port.c。
 */
static const key_cfg_t g_key_cfg[KEY_ID_COUNT] =
{
    [KEY_ID_POWER] = { .long_press_ms = 3000 },
    [KEY_ID_UP]    = { .repeat_interval_ms = 150 },
    [KEY_ID_DOWN]  = { .repeat_interval_ms = 150 },
};

/****************************************************************************/
/*                      运行时状态（core 层统一管理）                        */
/****************************************************************************/

static const key_port_driver_t *g_key_driver;       /* port 驱动实例         */
static key_t                    g_keys[KEY_ID_COUNT]; /* 按键运行时对象       */
static uint8_t                  g_initialized;      /* 已初始化标志           */
static uint32_t                 g_last_tick;        /* 上一轮扫描的毫秒时基   */

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  初始化按键模块
 * @return 0: 成功（已初始化时直接返回 0）, -1: port 驱动不可用或某个按键未配置
 * @note   内部获取 port 驱动、配置全部按键引脚，再把配置表里的 0 值解析成
 *         默认值后拷入运行时对象；任何一步失败都不置初始化标志。
 */
int key_init(void)
{
    uint32_t i;

    if (g_initialized)
    {
        return 0;
    }

    g_key_driver = key_port_get_driver();
    if (!g_key_driver || !g_key_driver->init || !g_key_driver->read || !g_key_driver->get_tick)
    {
        return -1;
    }

    /* port 层按 KEY_ID_* 逐个校验自己的引脚表，漏配时返回 -1 */
    if (g_key_driver->init() != 0)
    {
        return -1;
    }

    for (i = 0; i < (uint32_t)KEY_ID_COUNT; i++)
    {
        key_t *key = &g_keys[i];

        key->id                 = (key_id_t)i;
        key->debounce_ms        = g_key_cfg[i].debounce_ms
                                  ? g_key_cfg[i].debounce_ms
                                  : KEY_DEFAULT_DEBOUNCE_MS;
        key->long_press_ms      = g_key_cfg[i].long_press_ms
                                  ? g_key_cfg[i].long_press_ms
                                  : KEY_DEFAULT_LONG_PRESS_MS;
        key->click_timeout_ms   = g_key_cfg[i].click_timeout_ms
                                  ? g_key_cfg[i].click_timeout_ms
                                  : KEY_DEFAULT_CLICK_TIMEOUT_MS;
        key->repeat_interval_ms = g_key_cfg[i].repeat_interval_ms;

        key->ready               = 0;
        key->pressed             = 0;
        key->debounce_elapsed_ms = 0;

        key->state          = KEY_ST_NONE;
        key->ticks          = 0;
        key->repeat         = 0;
        key->event          = KEY_EVENT_NONE;
    }

    g_last_tick   = g_key_driver->get_tick();
    g_initialized = 1;
    return 0;
}

/**
 * @brief  注册按键事件回调
 * @param  cb        回调函数指针，传 NULL 取消回调
 * @param  user_data 回调时透传的用户数据
 */
void key_register_callback(key_callback_t cb, void *user_data)
{
    key_event_set_callback(cb, user_data);
}

/**
 * @brief  扫描全部按键（非阻塞）
 * @note   建议每 1ms 调用一次，但允许间隔抖动：内部按真实间隔累加 ticks。
 *         未初始化时直接返回。每键执行 read() → 消抖 → 状态机 → 事件回调，
 *         不含任何 delay / busy-wait。每个按键每轮最多产生一条事件。
 */
void key_scan(void)
{
    uint32_t i;
    uint32_t now;
    uint32_t delta;

    if (!g_initialized || !g_key_driver)
    {
        return;
    }

    /* 一轮扫描共用一个时基，delta 是本轮与上一轮的真实间隔 */
    now         = g_key_driver->get_tick();
    delta       = now - g_last_tick;
    g_last_tick = now;

    for (i = 0; i < (uint32_t)KEY_ID_COUNT; i++)
    {
        key_t      *key = &g_keys[i];
        key_event_t event;

        /* ticks 表示“进入当前阶段后的毫秒数”，饱和而不回绕 */
        if (key->ticks > (UINT32_MAX - delta))
        {
            key->ticks = UINT32_MAX;
        }
        else
        {
            key->ticks += delta;
        }

        key_filter_process(key, delta);

        event = key_state_process(key);
        if (event != KEY_EVENT_NONE)
        {
            key_event_dispatch(key, event);
        }
    }
}

/**
 * @brief  查询按键当前状态
 * @param  id 按键编号
 * @return 当前判定阶段；未初始化、编号越界或上电未就绪时返回 KEY_ST_NONE
 */
key_state_t key_get_state(key_id_t id)
{
    if (!g_initialized || (uint32_t)id >= (uint32_t)KEY_ID_COUNT)
    {
        return KEY_ST_NONE;
    }

    return g_keys[id].state;
}

/**
 * @brief  查询按键最近一次派发的事件
 * @param  id 按键编号
 * @return 最近一次派发的事件；未初始化、编号越界或从未产生事件时返回
 *         KEY_EVENT_NONE
 */
key_event_t key_get_event(key_id_t id)
{
    if (!g_initialized || (uint32_t)id >= (uint32_t)KEY_ID_COUNT)
    {
        return KEY_EVENT_NONE;
    }

    return g_keys[id].event;
}

/**
 * @brief  为单个按键的单个事件注册回调
 * @param  id        按键编号
 * @param  event     事件类型
 * @param  cb        回调函数指针，传 NULL 等价于注销
 * @param  user_data 回调时透传的用户数据，按事件独立保存
 * @note   编号或事件越界时静默忽略；不要求先调用 key_init()。
 */
void key_attach(key_id_t id, key_event_t event, key_callback_t cb, void *user_data)
{
    if ((uint32_t)id >= (uint32_t)KEY_ID_COUNT)
    {
        return;
    }

    if ((uint32_t)event == (uint32_t)KEY_EVENT_NONE || (uint32_t)event >= (uint32_t)KEY_EVENT_COUNT)
    {
        return;
    }

    g_keys[id].cb[event]           = cb;
    g_keys[id].cb_user_data[event] = user_data;
}

/**
 * @brief  注销单个按键的单个事件回调
 * @param  id    按键编号
 * @param  event 事件类型
 */
void key_detach(key_id_t id, key_event_t event)
{
    key_attach(id, event, NULL, NULL);
}

/**
 * @brief  查询本轮已确认的按压次数
 * @param  id 按键编号
 * @return 1: 单击, 2: 双击, >= 3: 连击；尚未确认、未初始化或越界时为 0
 */
uint32_t key_get_repeat_count(key_id_t id)
{
    if (!g_initialized || (uint32_t)id >= (uint32_t)KEY_ID_COUNT)
    {
        return 0;
    }

    return g_keys[id].repeat;
}

/**
 * @brief  查询按键是否处于按下状态
 * @param  id 按键编号
 * @return 1: 按下, 0: 释放；未初始化、上电未就绪或编号越界时返回 0
 */
uint8_t key_is_pressed(key_id_t id)
{
    if (!g_initialized || (uint32_t)id >= (uint32_t)KEY_ID_COUNT)
    {
        return 0;
    }

    if (!g_keys[id].ready)
    {
        return 0;
    }

    return g_keys[id].pressed;
}

/**
 * @brief  复位单个按键的判定进度
 * @param  id 按键编号
 * @note   保留消抖后的按下状态、ready 标志与回调表，只清状态机与计时；阶段按
 *         当前按下状态对齐，因此不会补发 PRESS/RELEASE。
 */
void key_reset(key_id_t id)
{
    key_t *key;

    if (!g_initialized || (uint32_t)id >= (uint32_t)KEY_ID_COUNT)
    {
        return;
    }

    key = &g_keys[id];

    /* 让阶段与当前按下状态对齐，复位后不会立刻补发一条 PRESS/RELEASE */
    if (!key->ready)
    {
        key->state = KEY_ST_NONE;
    }
    else if (key->pressed)
    {
        key->state = KEY_ST_PRESS;
    }
    else
    {
        key->state = KEY_ST_IDLE;
    }

    key->ticks               = 0;
    key->repeat              = 0;
    key->debounce_elapsed_ms = 0;
    key->event               = KEY_EVENT_NONE;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief  消抖处理，把采样确认成按下/未按下
 * @param  key   按键对象指针
 * @param  delta 本次扫描与上次扫描的间隔（ms）
 * @note   采用“稳定时间消抖”算法：
 *         采样与 pressed 不一致时用 delta 累加不一致时长；
 *         若持续 >= debounce_ms，则确认跳变并更新 pressed；
 *         若中途恢复一致，则把累加值清零。
 *         上电保护：先读到一次“松开”（ready）才开始认可跳变，避免上电或
 *         复位时按键仍被按住被误判为一次按下。无 delay，无 busy-wait。
 */
static void key_filter_process(key_t *key, uint32_t delta)
{
    uint8_t sample = g_key_driver->read(key->id);   /* 1 = 按下，port 已归一化 */

    /* 上电保护阶段：只等待一次“松开”，期间不产生任何跳变 */
    if (!key->ready)
    {
        key->debounce_elapsed_ms = 0;
        key->pressed             = 0;

        if (sample == 0)
        {
            key->ready = 1;
        }

        return;
    }

    if (sample != key->pressed)
    {
        if (key->debounce_elapsed_ms > (UINT32_MAX - delta))
        {
            key->debounce_elapsed_ms = UINT32_MAX;
        }
        else
        {
            key->debounce_elapsed_ms += delta;
        }

        if (key->debounce_elapsed_ms >= key->debounce_ms)
        {
            key->pressed             = sample;
            key->debounce_elapsed_ms = 0;
        }
    }
    else
    {
        key->debounce_elapsed_ms = 0;
    }
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
