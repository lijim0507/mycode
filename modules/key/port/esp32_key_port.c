/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "key_port.h"

#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_timer.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

#define KEY_PIN_COUNT   (sizeof(g_key_pins) / sizeof(g_key_pins[0]))

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief  按键引脚表的一行
 */
typedef struct
{
    key_id_t        id;             /* 按键编号                              */
    gpio_num_t      pin;            /* 引脚号                                */
    key_port_pull_t pull;           /* 内部上下拉                            */
} key_pin_t;

/****************************************************************************/
/*                      引脚表（换板子只改这里）                             */
/****************************************************************************/

/*
 * 每个 KEY_ID_* 都必须在此出现一次，顺序无关；漏配会让 key_init() 返回 -1。
 * 有效电平（按下时是高还是低）由 app 的 key_cfg_t 表提供，这里只配引脚与上下拉。
 */
static const key_pin_t g_key_pins[] =
{
    { KEY_ID_POWER, GPIO_NUM_4, KEY_PORT_PULL_UP },
    { KEY_ID_UP,    GPIO_NUM_1, KEY_PORT_PULL_UP },
    { KEY_ID_DOWN,  GPIO_NUM_2, KEY_PORT_PULL_UP },
};

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

static const key_pin_t *key_pin_find(key_id_t id);
static int              esp32_key_init(void);
static uint8_t          esp32_key_read(key_id_t id);
static uint32_t         esp32_key_tick(void);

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
        .init     = esp32_key_init,
        .read     = esp32_key_read,
        .get_tick = esp32_key_tick,
    };

    return &driver;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief  按按键编号查找引脚表
 * @param  id 按键编号
 * @return 命中返回表项指针，未配置返回 NULL
 */
static const key_pin_t *key_pin_find(key_id_t id)
{
    uint32_t i;

    for (i = 0; i < KEY_PIN_COUNT; i++)
    {
        if (g_key_pins[i].id == id)
        {
            return &g_key_pins[i];
        }
    }

    return NULL;
}

/**
 * @brief  配置全部按键引脚
 * @return 0: 成功, -1: 存在未配置的按键或 gpio_config 失败
 */
static int esp32_key_init(void)
{
    uint32_t i;

    for (i = 0; i < (uint32_t)KEY_ID_COUNT; i++)
    {
        const key_pin_t *entry = key_pin_find((key_id_t)i);
        gpio_config_t    io_conf = {0};

        if (!entry)
        {
            return -1;
        }

        io_conf.pin_bit_mask = (1ULL << entry->pin);
        io_conf.mode         = GPIO_MODE_INPUT;
        io_conf.pull_up_en   = (entry->pull == KEY_PORT_PULL_UP) ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE;
        io_conf.pull_down_en = (entry->pull == KEY_PORT_PULL_DOWN) ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE;
        io_conf.intr_type    = GPIO_INTR_DISABLE;

        if (gpio_config(&io_conf) != ESP_OK)
        {
            return -1;
        }
    }

    return 0;
}

/**
 * @brief  读取按键原始电平
 * @param  id 按键编号
 * @return 1: 高电平, 0: 低电平（未配置按 0 处理）
 */
static uint8_t esp32_key_read(key_id_t id)
{
    const key_pin_t *entry = key_pin_find(id);

    if (!entry)
    {
        return 0;
    }

    return (uint8_t)gpio_get_level(entry->pin);
}

/**
 * @brief  获取毫秒时基
 * @return 当前 tick 值（ms）
 */
static uint32_t esp32_key_tick(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
