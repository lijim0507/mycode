/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stddef.h>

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

static const key_cfg_t *key_cfg_find(const key_cfg_t *table, uint32_t count, key_id_t id);
static void             key_filter_process(key_t *key, uint32_t delta);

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
 * @param  table 按键配置表，每个 KEY_ID_* 都要有一项
 * @param  count 表项数量
 * @return 0: 成功（已初始化时直接返回 0）, -1: 配置表无效、port 驱动不可用、
 *         某个按键未配置或引脚配置失败
 * @note   先确认每个 KEY_ID_* 在配置表里都有表项，再调用 port 初始化引脚，
 *         最后把有效电平与回调拷入运行时对象；任何一步失败都不置初始化标志，
 *         可修正后重试。
 */
int key_init(const key_cfg_t *table, uint32_t count)
{
    uint32_t i;

    if (g_initialized)
    {
        return 0;
    }

    if (!table || count == 0U)
    {
        return -1;
    }

    g_key_driver = key_port_get_driver();
    if (!g_key_driver || !g_key_driver->init || !g_key_driver->read || !g_key_driver->get_tick)
    {
        return -1;
    }

    /* 先校验配置表，避免配置不全却已经把引脚配好 */
    for (i = 0; i < (uint32_t)KEY_ID_COUNT; i++)
    {
        if (!key_cfg_find(table, count, (key_id_t)i))
        {
            return -1;
        }
    }

    /* port 层按 KEY_ID_* 逐个校验自己的引脚表，漏配时返回 -1 */
    if (g_key_driver->init() != 0)
    {
        return -1;
    }

    for (i = 0; i < (uint32_t)KEY_ID_COUNT; i++)
    {
        const key_cfg_t *cfg = key_cfg_find(table, count, (key_id_t)i);
        key_t           *key = &g_keys[i];

        key->id                 = (key_id_t)i;
        key->active_level       = cfg->active_level ? 1U : 0U;

        key->state          = KEY_ST_NONE;
        key->ticks          = 0;
        key->repeat         = 0;
        key->event          = KEY_EVENT_NONE;

        key->ready               = 0;
        key->pressed             = 0;
        key->debounce_elapsed_ms = 0;

        key->cb        = cfg->cb;
        key->user_data = cfg->user_data;
    }

    g_last_tick   = g_key_driver->get_tick();
    g_initialized = 1;
    return 0;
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
 * @note   保留消抖后的按下状态、ready 标志与回调，只清状态机与计时；阶段按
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
 * @brief  按按键编号查找配置表项
 * @param  table 配置表
 * @param  count 表项数量
 * @param  id    按键编号
 * @return 命中返回表项指针，未配置返回 NULL
 */
static const key_cfg_t *key_cfg_find(const key_cfg_t *table, uint32_t count, key_id_t id)
{
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (table[i].id == id)
        {
            return &table[i];
        }
    }

    return NULL;
}

/**
 * @brief  消抖处理，把采样确认成按下/未按下
 * @param  key   按键对象指针
 * @param  delta 本次扫描与上次扫描的间隔（ms）
 * @note   先用 active_level 把 port 返回的原始电平归一化成按下/未按下，再做
 *         稳定时间消抖：与 pressed 不一致时用 delta 累加不一致时长，持续
 *         >= KEY_DEBOUNCE_MS 才确认跳变；中途恢复一致则把累加值清零。
 *         上电保护：先读到一次“松开”（ready）才开始认可跳变，避免上电或
 *         复位时按键仍被按住被误判为一次按下。无 delay，无 busy-wait。
 */
static void key_filter_process(key_t *key, uint32_t delta)
{
    uint8_t raw    = g_key_driver->read(key->id);
    uint8_t sample = (raw == key->active_level) ? 1U : 0U;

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

        if (key->debounce_elapsed_ms >= KEY_DEBOUNCE_MS)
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
