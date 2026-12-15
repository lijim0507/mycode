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

static void        key_state_enter(key_t *key, key_state_t state);
static key_event_t key_state_idle(key_t *key);
static key_event_t key_state_press(key_t *key);
static key_event_t key_state_release(key_t *key);
static key_event_t key_state_long_hold(key_t *key);

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  状态机处理（每次扫描都调用）
 * @param  key 按键对象指针
 * @return 本键本轮产生的事件，没有则返回 KEY_EVENT_NONE
 * @note   按按下状态而非边沿推进：先看消抖后的 pressed 与当前阶段是否相符，
 *         不符就迁移阶段并产出过程事件；相符则用 ticks 做时间驱动检查。
 *         因此漏扫几轮不会丢事件，只是判定被推迟。KEY_ST_NONE 只出现在上电
 *         尚未确认过“松开”的阶段。每轮最多一条事件。
 */
key_event_t key_state_process(key_t *key)
{
    /* 上电保护：状态未知，直到滤波层确认过一次“松开” */
    if (!key->ready)
    {
        key->state = KEY_ST_NONE;
        return KEY_EVENT_NONE;
    }

    if (key->state == KEY_ST_NONE)
    {
        key_state_enter(key, KEY_ST_IDLE);
    }

    switch (key->state)
    {
    case KEY_ST_IDLE:
        return key_state_idle(key);

    case KEY_ST_PRESS:
    case KEY_ST_MULTI:
        return key_state_press(key);

    case KEY_ST_RELEASE:
        return key_state_release(key);

    case KEY_ST_LONG_HOLD:
        return key_state_long_hold(key);

    case KEY_ST_NONE:
    default:
        key_state_enter(key, KEY_ST_IDLE);
        return KEY_EVENT_NONE;
    }
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief  迁移到指定阶段并重置阶段计时
 * @param  key   按键对象指针
 * @param  state 目标阶段
 * @note   阶段是互斥的，所以一个 ticks 就能同时充当长按计时、双击窗口和
 *         连发间隔，不必为每个阈值各存一个时间戳。
 */
static void key_state_enter(key_t *key, key_state_t state)
{
    key->state = state;
    key->ticks = 0;
}

/**
 * @brief  空闲阶段：等待第一次按下
 * @param  key 按键对象指针
 * @return 按下时返回 KEY_EVENT_PRESS，否则 KEY_EVENT_NONE
 * @note   每次从空闲开始新的一轮，repeat 从 1 重新计数。
 */
static key_event_t key_state_idle(key_t *key)
{
    if (!key->pressed)
    {
        return KEY_EVENT_NONE;
    }

    key->repeat = 1;
    key_state_enter(key, KEY_ST_PRESS);

    return KEY_EVENT_PRESS;
}

/**
 * @brief  按住阶段：KEY_ST_PRESS 与 KEY_ST_MULTI 共用
 * @param  key 按键对象指针
 * @return 松开返回 KEY_EVENT_RELEASE，超过长按阈值返回 KEY_EVENT_LONG_PRESS，
 *         否则 KEY_EVENT_NONE
 * @note   MULTI 是双击窗口内的第二次按下，判定逻辑与首次按下完全一致，
 *         区别只在 repeat 已经累加过。进入长按时清零 repeat，长按不计连击。
 */
static key_event_t key_state_press(key_t *key)
{
    if (!key->pressed)
    {
        key_state_enter(key, KEY_ST_RELEASE);
        return KEY_EVENT_RELEASE;
    }

    if (key->ticks >= KEY_LONG_PRESS_MS)
    {
        key->repeat = 0;
        key_state_enter(key, KEY_ST_LONG_HOLD);
        return KEY_EVENT_LONG_PRESS;
    }

    return KEY_EVENT_NONE;
}

/**
 * @brief  已松开阶段：等双击窗口到期，窗口内再次按下则继续连击
 * @param  key 按键对象指针
 * @return 再次按下返回 KEY_EVENT_PRESS；窗口到期按 repeat 返回
 *         KEY_EVENT_CLICK 或 KEY_EVENT_DOUBLE_CLICK；repeat 为 0（长按松开）
 *         时静默回到空闲，返回 KEY_EVENT_NONE
 */
static key_event_t key_state_release(key_t *key)
{
    if (key->pressed)
    {
        if (key->repeat < UINT32_MAX)
        {
            key->repeat++;
        }
        key_state_enter(key, KEY_ST_MULTI);
        return KEY_EVENT_PRESS;
    }

    if (key->ticks < KEY_CLICK_TIMEOUT_MS)
    {
        return KEY_EVENT_NONE;
    }

    /* 不清 repeat，窗口到期后仍可通过 key_get_repeat_count() 读到次数 */
    key_state_enter(key, KEY_ST_IDLE);

    if (key->repeat == 1U)
    {
        return KEY_EVENT_CLICK;
    }

    if (key->repeat >= 2U)
    {
        return KEY_EVENT_DOUBLE_CLICK;
    }

    return KEY_EVENT_NONE;
}

/**
 * @brief  长按保持阶段：按 KEY_REPEAT_INTERVAL_MS 产出连发
 * @param  key 按键对象指针
 * @return 松开返回 KEY_EVENT_RELEASE；连发间隔到期返回 KEY_EVENT_REPEAT；
 *         否则 KEY_EVENT_NONE
 * @note   KEY_REPEAT_INTERVAL_MS 为 0 表示禁用连发，此时只发一次 LONG_PRESS。
 */
static key_event_t key_state_long_hold(key_t *key)
{
    if (!key->pressed)
    {
        key_state_enter(key, KEY_ST_RELEASE);
        return KEY_EVENT_RELEASE;
    }

    if (KEY_REPEAT_INTERVAL_MS == 0U)
    {
        return KEY_EVENT_NONE;
    }

    if (key->ticks < KEY_REPEAT_INTERVAL_MS)
    {
        return KEY_EVENT_NONE;
    }

    /* 只清计时，保持在 LONG_HOLD 以便继续连发 */
    key->ticks = 0;

    return KEY_EVENT_REPEAT;
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
