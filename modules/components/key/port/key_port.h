
#ifndef __KEY_PORT_H_
#define __KEY_PORT_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>

#include "key.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief  按键引脚内部上下拉配置
 */
typedef enum
{
    KEY_PORT_PULL_NONE = 0,     /* 不启用内部上下拉                   */
    KEY_PORT_PULL_UP,           /* 启用内部上拉                       */
    KEY_PORT_PULL_DOWN,         /* 启用内部下拉                       */
} key_port_pull_t;

/**
 * @brief  按键平台抽象接口
 * @note   core 只通过本接口访问引脚与时基。引脚号与上下拉由各平台 port 文件
 *         内部的引脚表配置；有效电平与回调由 app 的 key_cfg_t 提供，port 只
 *         返回原始电平，归一化在 core 完成。
 */
typedef struct
{
    /**
     * @brief  配置全部按键引脚
     * @return 0: 成功, -1: 存在未配置的按键或引脚配置失败
     * @note   应按 KEY_ID_* 逐个检查引脚表，漏配时返回 -1，由 core 中止初始化
     */
    int      (*init)(void);

    /**
     * @brief  读取按键原始电平
     * @param  id 按键编号
     * @return 1: 高电平, 0: 低电平（不做极性归一化）
     */
    uint8_t  (*read)(key_id_t id);

    /**
     * @brief  获取毫秒时基
     * @return 当前 tick 值（ms），允许回绕
     */
    uint32_t (*get_tick)(void);
} key_port_driver_t;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  获取按键 port 驱动实例
 * @return 指向静态 const key_port_driver_t 的指针
 */
const key_port_driver_t *key_port_get_driver(void);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
