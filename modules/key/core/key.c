/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "key.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

/*  core 层内部接口（在各自 .c 中实现）                                     */
int  key_filter_process(key_t *key);
void key_state_process(key_t *key);
void key_event_dispatch(key_t *key, key_event_t event);

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  初始化按键对象
 * @param  key    按键对象指针
 * @param  config 初始化配置，read/get_tick 必填
 * @return 0: 成功, -1: 参数错误
 */
int key_init(key_t *key, const key_config_t *config)
{
    if (!key || !config || !config->read || !config->get_tick)
    {
        return -1;
    }

    key->read                = config->read;
    key->get_tick            = config->get_tick;
    key->callback            = NULL;
    key->user_data           = NULL;

    /* 默认配置 */
    key->debounce_ms         = config->debounce_ms ? config->debounce_ms : 10;
    key->long_press_ms       = config->long_press_ms ? config->long_press_ms : 1000;
    key->click_timeout_ms    = config->click_timeout_ms ? config->click_timeout_ms : 300;
    key->repeat_interval_ms  = config->repeat_interval_ms;

    /* 清零运行时状态 */
    key->raw_level           = 0;
    key->stable_level        = 0;
    key->last_stable_level   = 0;
    key->debounce_active     = 0;
    key->debounce_tick       = 0;
    key->state               = KEY_ST_IDLE;
    key->long_triggered      = 0;
    key->press_tick          = 0;
    key->click_count         = 0;
    key->click_timeout_tick  = 0;
    key->last_repeat_tick    = 0;

    return 0;
}

/**
 * @brief  注册按键事件回调
 * @param  key       按键对象指针
 * @param  cb        回调函数指针，传 NULL 取消回调
 * @param  user_data 回调时透传的用户数据
 * @return 0: 成功, -1: key 为 NULL
 */
int key_register_callback(key_t *key, key_callback_t cb, void *user_data)
{
    if (!key)
    {
        return -1;
    }

    key->callback  = cb;
    key->user_data = user_data;
    return 0;
}

/**
 * @brief  按键扫描（非阻塞）
 * @note   流程：read → filter → state → event
 *         filter 处理消抖，state 处理状态机与时间事件，
 *         state 每次扫描都运行（不仅电平变化时），以检测长按/双击/连击超时
 */
void key_scan(key_t *key)
{
    if (!key || !key->read || !key->get_tick) {
        return;
    }

    key_filter_process(key);
    key_state_process(key);
}

/**
 * @brief  批量按键扫描
 */
void key_manager_scan(key_manager_t *mgr)
{
    if (!mgr || !mgr->keys) {
        return;
    }

    for (uint32_t i = 0; i < mgr->num; i++) {
        key_scan(&mgr->keys[i]);
    }
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
