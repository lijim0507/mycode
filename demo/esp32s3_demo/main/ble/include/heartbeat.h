#ifndef __HEARTBEAT_H_
#define __HEARTBEAT_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* 心率模拟任务的刷新周期 */
#ifndef HEARTBEAT_TASK_PERIOD_MS
#define HEARTBEAT_TASK_PERIOD_MS    1000
#endif

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                          Exported Variables                              */
/****************************************************************************/

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 初始化心跳服务：清零状态并把服务注册进 GATT
 *
 * 必须在宿主任务启动前调用（服务表在 host 启动时才编译成属性表）。
 *
 * @return 0 成功, -1 NimBLE 注册失败
 */
int heartbeat_init(void);

/**
 * @brief 刷新一次心率值，范围 60~80
 */
void heartbeat_update(void);

/**
 * @brief 读取当前心率值
 *
 * @return 最近一次 heartbeat_update() 生成的心率值
 */
uint8_t heartbeat_get(void);

/**
 * @brief 发送心跳指示
 *
 * 只有对端已订阅指示且记录过连接句柄时才真正发送，否则直接返回。
 */
void heartbeat_send_indication(void);

/**
 * @brief CCCD 订阅变化时由 GATT 公共层转发
 *
 * @param attr_handle      发生变化的特征 value handle
 * @param indicate_enabled 对端是否已打开指示
 */
void heartbeat_on_subscribe(uint16_t attr_handle, bool indicate_enabled);

/**
 * @brief 心率模拟任务，每秒刷新一次心率并在已订阅时发送指示
 *
 * 由 main.c 用 xTaskCreate 创建。
 *
 * @param param 未使用，为满足 xTaskCreate 的函数签名而保留
 */
void heartbeat_task(void *param);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
