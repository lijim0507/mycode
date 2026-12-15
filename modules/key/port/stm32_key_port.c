/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "key_port.h"

/*
 * STM32 示例——根据实际 HAL 取消注释对应头文件：
 * #include "stm32f4xx_hal.h"
 *
 * 引脚表使用 HAL 的 GPIO_TypeDef / GPIO_PIN_x，因此需要先启用上面的头文件；
 * 其余逻辑（引脚表查找、上下拉推导、驱动表）与 esp32 版本完全一致。
 */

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
    key_id_t        id;             /* 按键编号                           */
    GPIO_TypeDef   *port;           /* GPIO 端口，如 GPIOE                */
    uint16_t        pin;            /* 引脚掩码，如 GPIO_PIN_3            */
    key_port_pull_t pull;           /* 内部上下拉                         */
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
    { KEY_ID_POWER, GPIOE, GPIO_PIN_3, KEY_PORT_PULL_UP },
    { KEY_ID_UP,    GPIOE, GPIO_PIN_4, KEY_PORT_PULL_UP },
    { KEY_ID_DOWN,  GPIOE, GPIO_PIN_5, KEY_PORT_PULL_UP },
};

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

static const key_pin_t *key_pin_find(key_id_t id);
static int              stm32_key_init(void);
static uint8_t          stm32_key_read(key_id_t id);
static uint32_t         stm32_key_tick(void);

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
        .init     = stm32_key_init,
        .read     = stm32_key_read,
        .get_tick = stm32_key_tick,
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
 * @return 0: 成功, -1: 存在未配置的按键
 * @note   HAL 版本：逐个查表并调用 HAL_GPIO_Init()，上下拉由引脚表的 pull 字段决定。
 */
static int stm32_key_init(void)
{
    uint32_t i;

    for (i = 0; i < (uint32_t)KEY_ID_COUNT; i++)
    {
        const key_pin_t *entry = key_pin_find((key_id_t)i);

        if (!entry)
        {
            return -1;
        }

        /*
        GPIO_InitTypeDef io_conf = {0};

        io_conf.Pin  = entry->pin;
        io_conf.Mode = GPIO_MODE_INPUT;
        io_conf.Pull = (entry->pull == KEY_PORT_PULL_UP) ? GPIO_PULLUP :
                       (entry->pull == KEY_PORT_PULL_DOWN) ? GPIO_PULLDOWN : GPIO_NOPULL;
        HAL_GPIO_Init(entry->port, &io_conf);
        */
        (void)entry;
    }

    return 0;
}

/**
 * @brief  读取按键原始电平
 * @param  id 按键编号
 * @return 1: 高电平, 0: 低电平（未配置按 0 处理）
 */
static uint8_t stm32_key_read(key_id_t id)
{
    const key_pin_t *entry = key_pin_find(id);

    if (!entry)
    {
        return 0;
    }

    /*
    return (uint8_t)HAL_GPIO_ReadPin(entry->port, entry->pin);
    */
    (void)entry;
    return 0;
}

/**
 * @brief  获取毫秒时基
 * @return 当前 tick 值（ms）
 */
static uint32_t stm32_key_tick(void)
{
    /* return HAL_GetTick(); */
    return 0;
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
