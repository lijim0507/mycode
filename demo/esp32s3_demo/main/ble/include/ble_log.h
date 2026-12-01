#ifndef __BLE_LOG_H_
#define __BLE_LOG_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>
#include <stdbool.h>

/* 默认时间源 BLE_LOG_GET_TIME_MS() 用 esp_timer_get_time() */
#include "esp_timer.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* 编译期裁剪级别：0=NONE 1=ERROR 2=WARN 3=INFO 4=DEBUG 5=VERBOSE，
   低于该级别的宏直接展开为空，格式串不进二进制 */
#ifndef BLE_LOG_OUTPUT_LEVEL
#define BLE_LOG_OUTPUT_LEVEL        5
#endif

/* 单行最大字节数（含结尾 '\n'），行缓冲分配在调用者栈上 */
#ifndef BLE_LOG_LINE_MAX
#define BLE_LOG_LINE_MAX            256
#endif

/* 运行期初始过滤级别，取值见 ble_log_level_t；运行中可用 ble_log_set_level() 再调 */
#ifndef BLE_LOG_DEFAULT_LEVEL
#define BLE_LOG_DEFAULT_LEVEL       BLE_LOG_LEVEL_INFO
#endif

/* 是否在行内输出时间戳 */
#ifndef BLE_LOG_USE_TIME
#define BLE_LOG_USE_TIME            1
#endif

/* 时间源，毫秒；换平台时覆盖这个宏即可 */
#ifndef BLE_LOG_GET_TIME_MS
#define BLE_LOG_GET_TIME_MS()       ((uint32_t)(esp_timer_get_time() / 1000ULL))
#endif

#if (BLE_LOG_OUTPUT_LEVEL >= 1)
#define BLE_LOG_E(tag, format, ...) ble_log_write(BLE_LOG_LEVEL_ERROR, tag, format, ##__VA_ARGS__)
#else
#define BLE_LOG_E(tag, format, ...) ((void)0)
#endif

#if (BLE_LOG_OUTPUT_LEVEL >= 2)
#define BLE_LOG_W(tag, format, ...) ble_log_write(BLE_LOG_LEVEL_WARN, tag, format, ##__VA_ARGS__)
#else
#define BLE_LOG_W(tag, format, ...) ((void)0)
#endif

#if (BLE_LOG_OUTPUT_LEVEL >= 3)
#define BLE_LOG_I(tag, format, ...) ble_log_write(BLE_LOG_LEVEL_INFO, tag, format, ##__VA_ARGS__)
#else
#define BLE_LOG_I(tag, format, ...) ((void)0)
#endif

#if (BLE_LOG_OUTPUT_LEVEL >= 4)
#define BLE_LOG_D(tag, format, ...) ble_log_write(BLE_LOG_LEVEL_DEBUG, tag, format, ##__VA_ARGS__)
#else
#define BLE_LOG_D(tag, format, ...) ((void)0)
#endif

#if (BLE_LOG_OUTPUT_LEVEL >= 5)
#define BLE_LOG_V(tag, format, ...) ble_log_write(BLE_LOG_LEVEL_VERBOSE, tag, format, ##__VA_ARGS__)
#else
#define BLE_LOG_V(tag, format, ...) ((void)0)
#endif

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief 日志级别，取值顺序与 ESP-IDF 的 esp_log_level_t 一致。
 *
 * 顺序刻意对齐，ESP32 侧需要转换时可以直接强转，零成本。
 */
typedef enum {
    BLE_LOG_LEVEL_NONE = 0,
    BLE_LOG_LEVEL_ERROR,
    BLE_LOG_LEVEL_WARN,
    BLE_LOG_LEVEL_INFO,
    BLE_LOG_LEVEL_DEBUG,
    BLE_LOG_LEVEL_VERBOSE
} ble_log_level_t;

/****************************************************************************/
/*                          Exported Variables                              */
/****************************************************************************/

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 初始化日志通道：注册日志服务并创建发送互斥量
 *
 * 过滤级别、时间源、行宽等全部走 ble_log.h 顶部的编译期宏，无运行期入参。
 * 必须在宿主任务启动前调用（NimBLE 在 host 启动时才把服务描述编译成属性表），
 * 由 gatt_common_register_services() 统一调度。
 *
 * @return 0 成功, -1 编译期配置非法, -2 服务注册失败（时机不对或资源不足）
 */
int  ble_log_init(void);

/**
 * @brief 停止写日志
 *
 * @return 0 始终成功
 * @note 只清本地状态；服务与特征已注册进协议栈，无法注销。
 */
int  ble_log_deinit(void);

/**
 * @brief 设置运行期过滤级别
 *
 * @param level 目标级别，超出范围的值被忽略
 * @note 只能比编译期 BLE_LOG_OUTPUT_LEVEL 更严格，放宽无效。
 */
void ble_log_set_level(ble_log_level_t level);

/**
 * @brief 格式化一行日志并通过 BLE 通知特征发出
 *
 * 未连接或对端未订阅时在格式化之前就返回，不付出 vsnprintf 的开销。
 * 单行超过 MTU - 3 时按 MTU 分片连续发送，分片过程由互斥量保护。
 *
 * @param level  日志级别，取 ble_log_level_t
 * @param tag    日志标签，NULL 按空串处理
 * @param format printf 风格格式串，NULL 时直接返回
 * @note  行格式固定为 "I (1234567) TAG: 正文\n"，时间源为 NULL 时省略括号段。
 *        一般用 BLE_LOG_E/W/I/D/V 宏调用。
 */
void ble_log_write(ble_log_level_t level, const char *tag, const char *format, ...);

/**
 * @brief 连接状态变化时由 GAP 事件回调转发
 *
 * @param conn_handle 连接句柄
 * @param connected   true 表示刚建立连接，false 表示已断开
 */
void ble_log_on_connect(uint16_t conn_handle, bool connected);

/**
 * @brief CCCD 订阅变化时由 GATT 订阅回调转发
 *
 * 只有 attr_handle 命中日志特征时才记录状态；对端刚打开通知时
 * 会立即发出一条上线提示，让手机端马上看到输出。
 *
 * @param attr_handle    发生变化的特征 value handle
 * @param notify_enabled 对端是否已打开通知
 */
void ble_log_on_subscribe(uint16_t attr_handle, bool notify_enabled);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
