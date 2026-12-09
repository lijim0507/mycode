
#ifndef __KEY_H_
#define __KEY_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief  平台 GPIO 读取回调
 * @return 1: 按键按下, 0: 按键释放
 * @note   由 port 层实现，内部处理有效电平（高有效/低有效）的归一化，
 *         core 层统一认为 1 = 按下
 */
typedef uint8_t (*key_read_fn_t)(void);

/**
 * @brief  平台 Tick 获取回调
 * @return 当前 tick 值（单位：ms）
 * @note   由 port 层实现，core 层所有时间判断均以此为基准
 */
typedef uint32_t (*key_tick_fn_t)(void);

/**
 * @brief  按键事件枚举
 */
typedef enum {
    KEY_EVENT_NONE          = 0,
    KEY_EVENT_PRESS,            /* 按下（消抖确认后）                     */
    KEY_EVENT_RELEASE,          /* 释放（消抖确认后）                     */
    KEY_EVENT_CLICK,            /* 单击（释放后超时判定）                 */
    KEY_EVENT_DOUBLE_CLICK,     /* 双击（两次单击间隔内）                 */
    KEY_EVENT_LONG_PRESS,       /* 长按（按住超过 long_press_ms）         */
    KEY_EVENT_REPEAT,           /* 连击（长按后按 repeat_interval_ms 重复）*/
} key_event_t;

/**
 * @brief  按键状态机内部状态
 */
typedef enum {
    KEY_ST_IDLE        = 0,
    KEY_ST_PRESSED     = 1,
    KEY_ST_LONG_PRESS  = 2,
} key_state_t;

struct key;
typedef struct key key_t;

/**
 * @brief  按键事件回调
 * @param  key       触发事件的按键对象指针
 * @param  event     事件类型
 * @param  user_data 注册时传入的用户数据
 */
typedef void (*key_callback_t)(key_t *key, key_event_t event, void *user_data);

/**
 * @brief  按键初始化配置
 * @note   read 与 get_tick 由 port 层提供；时间参数为 0 时使用默认值。
 */
typedef struct
{
    key_read_fn_t read;              /* GPIO 读取函数（port 实现）       */
    key_tick_fn_t get_tick;          /* Tick 获取函数（port 实现）       */
    uint32_t      debounce_ms;       /* 消抖时间（ms），0 = 默认 10      */
    uint32_t      long_press_ms;     /* 长按阈值（ms），0 = 默认 1000    */
    uint32_t      click_timeout_ms;  /* 双击超时（ms），0 = 默认 300     */
    uint32_t      repeat_interval_ms;/* 连击间隔（ms），0 = 禁用          */
} key_config_t;

/**
 * @brief  按键对象
 * @note   每个物理按键对应一个 key_t 实例，内存由调用方分配。
 *         使用前必须调用 key_init() 初始化配置。
 */
struct key {
    /********************************************************************/
    /*                     平台抽象层（由 port 填充）                     */
    /********************************************************************/
    key_read_fn_t  read;            /* GPIO 读取函数（port 实现）       */
    key_tick_fn_t  get_tick;        /* Tick 获取函数（port 实现）       */

    /********************************************************************/
    /*                     回调                                          */
    /********************************************************************/
    key_callback_t callback;        /* 事件回调（用户注册）             */
    void          *user_data;       /* 回调用户数据                      */

    /********************************************************************/
    /*                     配置参数                                      */
    /********************************************************************/
    uint32_t debounce_ms;           /* 消抖时间（ms），默认 10           */
    uint32_t long_press_ms;         /* 长按阈值（ms），默认 1000         */
    uint32_t click_timeout_ms;      /* 双击超时（ms），默认 300          */
    uint32_t repeat_interval_ms;    /* 连击间隔（ms），0 = 禁用，默认 0  */

    /********************************************************************/
    /*                     原始 / 稳定电平                                */
    /********************************************************************/
    uint8_t  raw_level;             /* 当前原始读数（未消抖）           */
    uint8_t  stable_level;          /* 消抖后的稳定电平                  */
    uint8_t  last_stable_level;     /* 前一稳定电平（用于边沿检测）     */

    /********************************************************************/
    /*                     消抖内部状态                                  */
    /********************************************************************/
    uint8_t  debounce_active;       /* 消抖进行中标志                    */
    uint32_t debounce_tick;         /* 消抖起始 tick                      */

    /********************************************************************/
    /*                     状态机内部状态                                */
    /********************************************************************/
    uint8_t  state;                 /* 当前状态（key_state_t）           */
    uint8_t  long_triggered;        /* 长按已触发标志（只触发一次）     */
    uint32_t press_tick;            /* 按下时刻 tick（用于长按计时）    */

    /********************************************************************/
    /*                     单击 / 双击追踪                               */
    /********************************************************************/
    uint8_t  click_count;           /* 累积单击次数                      */
    uint32_t click_timeout_tick;    /* 双击超时参考时刻                  */

    /********************************************************************/
    /*                     连击追踪                                      */
    /********************************************************************/
    uint32_t last_repeat_tick;      /* 上次连击事件时刻                  */
};

/**
 * @brief  多按键管理器
 * @note   管理一组 key_t 实例，通过 key_manager_scan() 批量扫描
 */
typedef struct {
    key_t    *keys;                 /* 按键数组指针                       */
    uint32_t  num;                  /* 按键数量                          */
} key_manager_t;

/****************************************************************************/
/*                      Exported Functions                                  */
/****************************************************************************/

/**
 * @brief  初始化按键对象
 * @param  key    按键对象指针
 * @param  config 初始化配置，read/get_tick 必填
 * @return 0: 成功, -1: 参数错误
 * @note   清零内部状态与回调；时间参数为 0 时使用默认值。
 */
int key_init(key_t *key, const key_config_t *config);

/**
 * @brief  注册按键事件回调
 * @param  key       按键对象指针
 * @param  cb        回调函数指针，传 NULL 取消回调
 * @param  user_data 回调时透传的用户数据
 * @return 0: 成功, -1: key 为 NULL
 */
int key_register_callback(key_t *key, key_callback_t cb, void *user_data);

/**
 * @brief  按键扫描（非阻塞）
 * @param  key  按键对象指针
 * @note   每个按键约 1ms 调用一次。内部流程：
 *         read() → 消抖 → 状态机 → 事件回调
 *         不含任何 delay / busy-wait，可放入定时器中断或 RTOS 任务中调用。
 */
void key_scan(key_t *key);

/**
 * @brief  批量按键扫描（非阻塞）
 * @param  mgr 按键管理器指针
 * @note   等价于对 mgr->keys 中每个按键分别调用 key_scan()
 */
void key_manager_scan(key_manager_t *mgr);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
