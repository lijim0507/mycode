/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "key_port.h"

#include <time.h>

/*
 * Linux 示例——真实项目可通过 /sys/class/gpio/、libgpiod 或 /dev/input/eventX
 * 读取按键；此处以静态数组模拟（适合单元测试或 CI 环境），
 * 用 linux_key_simulate_press()/linux_key_simulate_release() 注入状态。
 */

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

static int      linux_key_init(void);
static uint8_t  linux_key_read(key_id_t id);
static uint32_t linux_key_tick(void);

/****************************************************************************/
/*                          Static Variables                                */
/****************************************************************************/

static uint8_t g_sim_state[KEY_ID_COUNT];   /* 0: 释放, 1: 按下 */

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  获取按键 port 驱动实例
 * @return 指向静态 const key_port_driver_t 的指针
 */
const key_port_driver_t *key_port_get_driver(void)
{
    static const key_port_driver_t driver =
    {
        .init     = linux_key_init,
        .read     = linux_key_read,
        .get_tick = linux_key_tick,
    };

    return &driver;
}

/**
 * @brief  模拟按键按下（测试用）
 * @param  id 按键编号
 */
void linux_key_simulate_press(key_id_t id)
{
    if ((uint32_t)id < (uint32_t)KEY_ID_COUNT)
    {
        g_sim_state[id] = 1;
    }
}

/**
 * @brief  模拟按键释放（测试用）
 * @param  id 按键编号
 */
void linux_key_simulate_release(key_id_t id)
{
    if ((uint32_t)id < (uint32_t)KEY_ID_COUNT)
    {
        g_sim_state[id] = 0;
    }
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief  初始化模拟按键状态
 * @return 0: 恒为成功
 * @note   linux 端口没有真实引脚，因此不需要查表校验。
 */
static int linux_key_init(void)
{
    uint32_t i;

    for (i = 0; i < (uint32_t)KEY_ID_COUNT; i++)
    {
        g_sim_state[i] = 0;
    }

    return 0;
}

/**
 * @brief  读取模拟按键状态
 * @param  id 按键编号
 * @return 1: 按下, 0: 释放（越界按释放处理）
 */
static uint8_t linux_key_read(key_id_t id)
{
    if ((uint32_t)id >= (uint32_t)KEY_ID_COUNT)
    {
        return 0;
    }

    return g_sim_state[id];
}

/**
 * @brief  获取毫秒时基
 * @return 单调时钟毫秒数
 */
static uint32_t linux_key_tick(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
