/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "key_demo.h"

#include <stddef.h>
#include <stdint.h>

#include "esp_log.h"

#include "os/os_task.h"
#include "os/os_time.h"

#include "key.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/
#define TAG                 "KEY_DEMO"

#define KEY_DEMO_TASK_STACK 3072
#define KEY_DEMO_TASK_PRIO  5
#define KEY_DEMO_SCAN_MS    1

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/
static const char *key_demo_event_name(key_event_t event);
static void        key_demo_power_cb(key_id_t id, key_event_t event, void *user_data);
static void        key_demo_up_cb(key_id_t id, key_event_t event, void *user_data);
static void        key_demo_down_cb(key_id_t id, key_event_t event, void *user_data);
static void        key_demo_task(void *param);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

static const key_cfg_t g_key_cfgs[] =
{
    { .id = KEY_ID_POWER, .active_level = 0, .cb = key_demo_power_cb, .user_data = NULL },
    { .id = KEY_ID_UP,    .active_level = 0, .cb = key_demo_up_cb,    .user_data = NULL },
    { .id = KEY_ID_DOWN,  .active_level = 0, .cb = key_demo_down_cb,  .user_data = NULL },
};

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 启动按键演示
 *
 * @return 0 成功；-1 key_init 失败；-2 任务创建失败
 */
int key_demo_start(void)
{
    uint32_t count = (uint32_t)(sizeof(g_key_cfgs) / sizeof(g_key_cfgs[0]));

    if (key_init(g_key_cfgs, count) != 0)
    {
        ESP_LOGE(TAG, "key_init failed");
        return -1;
    }

    os_task_config_t task_cfg = {
        .name = "key_demo",
        .entry = key_demo_task,
        .arg = NULL,
        .stack_size = KEY_DEMO_TASK_STACK,
        .priority = KEY_DEMO_TASK_PRIO,
    };
    if (os_task_create(&task_cfg) != EF_OK)
    {
        ESP_LOGE(TAG, "create key task failed");
        return -2;
    }

    return 0;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief 事件名转字符串，供日志打印
 * @param event 事件类型
 * @return 事件名称
 */
static const char *key_demo_event_name(key_event_t event)
{
    switch (event)
    {
    case KEY_EVENT_PRESS:
        return "PRESS";

    case KEY_EVENT_RELEASE:
        return "RELEASE";

    case KEY_EVENT_CLICK:
        return "CLICK";

    case KEY_EVENT_DOUBLE_CLICK:
        return "DOUBLE_CLICK";

    case KEY_EVENT_LONG_PRESS:
        return "LONG_PRESS";

    case KEY_EVENT_REPEAT:
        return "REPEAT";

    default:
        return "UNKNOWN";
    }
}

/**
 * @brief POWER 按键回调
 * @param id        触发事件的按键编号
 * @param event     事件类型
 * @param user_data 配置表项里的用户数据
 * @note  每个按键在配置表里各自注册回调，事件通过 event 参数传入。
 */
static void key_demo_power_cb(key_id_t id, key_event_t event, void *user_data)
{
    (void)id;
    (void)user_data;

    ESP_LOGI(TAG, "POWER %s", key_demo_event_name(event));
}

/**
 * @brief UP 按键回调
 * @param id        触发事件的按键编号
 * @param event     事件类型
 * @param user_data 配置表项里的用户数据
 */
static void key_demo_up_cb(key_id_t id, key_event_t event, void *user_data)
{
    (void)id;
    (void)user_data;

    ESP_LOGI(TAG, "UP %s", key_demo_event_name(event));
}

/**
 * @brief DOWN 按键回调
 * @param id        触发事件的按键编号
 * @param event     事件类型
 * @param user_data 配置表项里的用户数据
 */
static void key_demo_down_cb(key_id_t id, key_event_t event, void *user_data)
{
    (void)id;
    (void)user_data;

    ESP_LOGI(TAG, "DOWN %s", key_demo_event_name(event));
}

/**
 * @brief 循环调用 key_scan()，每次间隔 KEY_DEMO_SCAN_MS 毫秒
 * @param param 未使用
 */
static void key_demo_task(void *param)
{
    (void)param;

    for (;;)
    {
        key_scan();
        os_time_delay_ms(KEY_DEMO_SCAN_MS);
    }
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
