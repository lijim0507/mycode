
#ifndef __KEY_H_
#define __KEY_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* 时间参数默认值：配置表里对应列为 0 时使用下列值，可在编译选项中覆盖 */
#ifndef KEY_DEFAULT_DEBOUNCE_MS
#define KEY_DEFAULT_DEBOUNCE_MS         10U
#endif

#ifndef KEY_DEFAULT_LONG_PRESS_MS
#define KEY_DEFAULT_LONG_PRESS_MS       1000U
#endif

#ifndef KEY_DEFAULT_CLICK_TIMEOUT_MS
#define KEY_DEFAULT_CLICK_TIMEOUT_MS    300U
#endif

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief  按键编号
 * @note   新增按键时在此追加枚举值，并同步 core/key.c 的时间参数表和
 *         port/<platform>_key_port.c 的引脚表；port 漏配某个编号会由
 *         key_init() 返回错误，不会静默失效。
 */
typedef enum {
    KEY_ID_POWER = 0,
    KEY_ID_UP,
    KEY_ID_DOWN,
    KEY_ID_COUNT                /* 按键数量哨兵，不是按键 */
} key_id_t;

/**
 * @brief  按键事件枚举
 * @note   同时包含过程边沿事件（PRESS/RELEASE，状态迁移时派发）与判定
 *         结果事件（CLICK/DOUBLE_CLICK/LONG_PRESS/REPEAT）。只关心结果的
 *         应用在回调里只处理需要的 case 即可。按下/松开等阶段也可通过
 *         key_get_state() 查询。
 */
typedef enum {
    KEY_EVENT_NONE          = 0,
    KEY_EVENT_PRESS,            /* 按下（消抖确认后）                     */
    KEY_EVENT_RELEASE,          /* 释放（消抖确认后）                     */
    KEY_EVENT_CLICK,            /* 单击（双击窗口超时后判定）             */
    KEY_EVENT_DOUBLE_CLICK,     /* 双击（窗口内按 >= 2 次）               */
    KEY_EVENT_LONG_PRESS,       /* 长按（按住超过 long_press_ms）         */
    KEY_EVENT_REPEAT,           /* 长按重复（按住期间每 repeat_interval_ms）*/
    KEY_EVENT_COUNT             /* 事件数量哨兵，不是事件 */
} key_event_t;

/**
 * @brief  按键状态（判定阶段，不保证与物理按键状态一致）
 * @note   KEY_ST_RELEASE 期间按键物理上已经松开，只是在等双击窗口；
 *         KEY_ST_MULTI 期间按键物理上是按住的（双击窗口内的第二次按下）。
 *         因此状态不等于物理按键状态，需要物理状态请自行读引脚或结合事件判断。
 */
typedef enum {
    KEY_ST_NONE      = 0,           /* 未就绪：上电后还没读到过“松开” */
    KEY_ST_IDLE,                    /* 空闲：等待第一次按下             */
    KEY_ST_PRESS,                   /* 按住中，未到长按阈值             */
    KEY_ST_RELEASE,                 /* 已松开，等双击窗口               */
    KEY_ST_MULTI,                   /* 双击窗口内第二次按下             */
    KEY_ST_LONG_HOLD,               /* 长按按住中                       */
} key_state_t;

/**
 * @brief  按键事件回调
 * @param  id        触发事件的按键编号
 * @param  event     事件类型
 * @param  user_data 注册时传入的用户数据
 * @note   回调在 key_scan() 上下文执行，不得阻塞。
 */
typedef void (*key_callback_t)(key_id_t id, key_event_t event, void *user_data);

/****************************************************************************/
/*                      Exported Functions                                  */
/****************************************************************************/

/**
 * @brief  初始化按键模块
 * @return 0: 成功（已初始化时直接返回 0）, -1: port 驱动不可用或某个按键未配置
 * @note   内部获取 port 驱动、配置全部按键引脚，并按 core/key.c 的配置表
 *         解析时间参数；调用前无需也无法传入任何硬件参数。
 */
int key_init(void);

/**
 * @brief  注册全局事件回调（所有按键、所有事件）
 * @param  cb        回调函数指针，传 NULL 取消回调
 * @param  user_data 回调时透传的用户数据
 * @note   可在 key_init() 之前或之后调用，随时替换。与 key_attach() 注册的
 *         单事件回调互不影响：两者都注册时，先调 key_attach() 注册的回调，
 *         再调本接口注册的全局回调。
 */
void key_register_callback(key_callback_t cb, void *user_data);

/**
 * @brief  为单个按键的单个事件注册回调
 * @param  id        按键编号
 * @param  event     事件类型，KEY_EVENT_NONE 与 KEY_EVENT_COUNT 无效
 * @param  cb        回调函数指针，传 NULL 等价于 key_detach()
 * @param  user_data 回调时透传的用户数据，按事件独立保存
 * @note   每个 (按键, 事件) 只有一个槽位，重复注册覆盖旧的；编号或事件越界
 *         时静默忽略。回调表不受 key_init() 与 key_reset() 影响，可在初始化
 *         前注册。回调在 key_scan() 上下文执行，不得阻塞。
 */
void key_attach(key_id_t id, key_event_t event, key_callback_t cb, void *user_data);

/**
 * @brief  注销单个按键的单个事件回调
 * @param  id    按键编号
 * @param  event 事件类型
 * @note   编号或事件越界时静默忽略。
 */
void key_detach(key_id_t id, key_event_t event);

/**
 * @brief  查询本轮已确认的按压次数
 * @param  id 按键编号
 * @return 1: 单击, 2: 双击, >= 3: 连击；尚未确认、未初始化或越界时为 0
 * @note   在 KEY_EVENT_CLICK / KEY_EVENT_DOUBLE_CLICK 产生后仍可读，用于
 *         区分三击及以上；下一次按下或 key_reset() 才清零。进入长按后
 *         清零（长按不计入连击）。计数不设上限。
 */
uint32_t key_get_repeat_count(key_id_t id);

/**
 * @brief  查询按键是否处于按下状态
 * @param  id 按键编号
 * @return 1: 按下, 0: 释放；未初始化、上电未就绪或编号越界时返回 0
 * @note   读的是消抖后的按下状态，抖动期间保持上一次确认值，与物理按键
 *         状态可能存在 debounce_ms 的延迟。
 */
uint8_t key_is_pressed(key_id_t id);

/**
 * @brief  复位单个按键的判定进度
 * @param  id 按键编号
 * @note   清空状态机、计时与连击计数，但保留消抖后的按下状态、ready 标志与
 *         已注册的回调；阶段会与当前按下状态对齐，因此不会因复位补发一条
 *         PRESS/RELEASE。常用于页面切换或输入框激活时丢弃未完成的判定。
 */
void key_reset(key_id_t id);

/**
 * @brief  扫描全部按键（非阻塞）
 * @note   建议每 1ms 调用一次。未初始化时直接返回。内部对每个按键执行
 *         read() → 消抖 → 状态机 → 事件回调，不含任何 delay / busy-wait。
 *         每个按键每轮最多产生一条事件。
 */
void key_scan(void);

/**
 * @brief  查询按键当前状态
 * @param  id 按键编号
 * @return 当前判定阶段；未初始化、编号越界或上电未就绪时返回 KEY_ST_NONE
 * @note   返回的是判定阶段而非物理按键状态，KEY_ST_RELEASE / KEY_ST_MULTI
 *         期间两者不一致，详见 key_state_t 说明。
 */
key_state_t key_get_state(key_id_t id);

/**
 * @brief  查询按键最近一次派发的事件
 * @param  id 按键编号
 * @return 最近一次派发的事件；未初始化、编号越界或从未产生事件时返回
 *         KEY_EVENT_NONE
 * @note   只读不清：同一事件会被重复读到，直到产生新事件为止，因此
 *         不存在“谁先读谁清”的竞争。与事件回调可同时使用，互不影响。
 */
key_event_t key_get_event(key_id_t id);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
