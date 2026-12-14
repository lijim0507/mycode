
#ifndef __KEY_INTERNAL_H_
#define __KEY_INTERNAL_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>

#include "key.h"
#include "key_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief  单个按键的时间参数，即 core/key.c 配置表的一行
 */
typedef struct
{
    uint32_t debounce_ms;           /* 消抖时间（ms），0 = 取默认值      */
    uint32_t long_press_ms;         /* 长按阈值（ms），0 = 取默认值      */
    uint32_t click_timeout_ms;      /* 双击超时（ms），0 = 取默认值      */
    uint32_t repeat_interval_ms;    /* 连击间隔（ms），0 = 禁用          */
} key_cfg_t;

/**
 * @brief  按键运行时对象
 * @note   字段划分参考 MultiButton（state / ticks / repeat / event / pressed /
 *         debounce 计数器），但全部使用整型而不是位域：state、repeat、event 都
 *         不受位宽限制，ticks 与 debounce_elapsed_ms 以毫秒计，可表示任意时长。
 *         core 只认按下/未按下：port 层已把引脚极性归一化成 1 = 按下，因此这里
 *         没有 MultiButton 的 active_level，也不保存原始采样。数组由 core/key.c
 *         内部持有，外部不可见。
 */
typedef struct
{
    /*                     标识与配置参数                                */
    key_id_t id;                    /* 按键编号（port 层据此读引脚）     */
    uint32_t debounce_ms;           /* 消抖时间（ms）                     */
    uint32_t long_press_ms;         /* 长按阈值（ms）                     */
    uint32_t click_timeout_ms;      /* 双击超时（ms）                     */
    uint32_t repeat_interval_ms;    /* 连击间隔（ms），0 = 禁用           */

    /*                     状态机                                          */
    key_state_t state;              /* 当前判定阶段（key_state_t）        */
    uint32_t    ticks;              /* 进入当前阶段后经过的毫秒数         */
    uint32_t    repeat;             /* 本轮已确认的按压次数，不设上限     */
    key_event_t event;              /* 最近一次派发的事件（只读不清）     */

    /*                     按下状态与消抖                                  */

    uint8_t  ready;                 /* 已确认过松开，pressed 可信         */
    uint8_t  pressed;               /* 消抖后的按下状态：1 = 按下         */
    uint32_t debounce_elapsed_ms;   /* 采样与 pressed 不一致已持续的毫秒数 */


    /*                     事件回调表（按事件下标存放）                    */
    key_callback_t cb[KEY_EVENT_COUNT];             /* 单事件回调槽位      */
    void          *cb_user_data[KEY_EVENT_COUNT];   /* 各事件的用户数据    */
} key_t;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  状态机处理，产出事件
 * @param  key  按键对象指针
 * @return 本键本轮产生的事件，没有则返回 KEY_EVENT_NONE
 * @note   按按下状态而非边沿推进：先看消抖后的 pressed 与当前阶段是否相符，
 *         不符就迁移阶段并产出过程事件（PRESS/RELEASE/LONG_PRESS）；相符则
 *         用 ticks 做时间驱动检查（长按阈值、连发间隔、双击窗口）。漏扫几轮
 *         不会丢事件，只是判定被推迟。
 *         本函数不调用分发，事件由 key_scan() 统一派发。
 */
key_event_t key_state_process(key_t *key);

/**
 * @brief  设置事件回调
 * @param  cb        回调函数指针，可为 NULL
 * @param  user_data 回调时透传的用户数据
 */
void key_event_set_callback(key_callback_t cb, void *user_data);

/**
 * @brief  事件分发
 * @param  key   按键对象指针
 * @param  event 事件类型
 * @note  记录到 key->event 供查询接口读取，再依次调用该键对应事件的
 *        回调与全局回调；两者都注册时都会执行。
 */
void key_event_dispatch(key_t *key, key_event_t event);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
