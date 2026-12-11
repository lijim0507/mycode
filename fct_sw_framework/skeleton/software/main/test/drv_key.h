#ifndef __DRV_KEY_H
#define __DRV_KEY_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief 本工装的按键编号
 *
 * 按本工装实际存在的键定义，没有的键不要写，避免出现永远返回 false 的接口。
 */
typedef enum
{
    DRV_KEY_ID_OP = 0, /* 起停键：空闲态开一轮，测试态结束本轮 */
    DRV_KEY_ID_COUNT,
} drv_key_id_t;

/**
 * @brief 初始化全部按键 GPIO，使能内部上拉
 *
 * @return 0 成功；负值失败
 */
int32_t drv_key_init(void);

/**
 * @brief 采样全部按键，更新消抖状态与按下边沿
 *
 * 必须由调用方以固定周期（10ms）调用；内部对电平连续 30ms 确认后才更新
 * 稳定状态，确认按下时置一拍按下边沿。
 */
void drv_key_poll(void);

/**
 * @brief 查询指定按键本拍是否产生按下边沿
 *
 * @param key 按键编号
 * @return true 本拍刚确认按下；false 无按下边沿或编号越界
 *
 * @note 边沿只在本拍有效，下一次 drv_key_poll() 会清除。
 */
bool drv_key_rising(drv_key_id_t key);

#ifdef __cplusplus
}
#endif

#endif /* __DRV_KEY_H */
