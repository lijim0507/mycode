#ifndef __APP_TEST_H
#define __APP_TEST_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief 一个测试模式的三个入口。
 *
 * 三个函数都必须给出，某个模式不需要的动作填空函数。
 * main 只写本模式在干什么，模式之间的切换条件统一写在 app_test.c 的
 * app_test_transition() 里，模式函数内不出现切换动作。
 */
typedef struct
{
    void (*enter)(void); /* 进入模式时执行一次 */
    void (*main)(void);  /* 模式运行中每拍执行一次 */
    void (*exit)(void);  /* 离开模式时执行一次 */
} app_test_mode_t;

/**
 * @brief 一个测试阶段
 *
 * run 是一次完整测试（如电源、外设、通讯），阻塞执行并返回本阶段是否通过。
 * 阶段函数不得修改阶段号、不得切换模式、不得写产线两线；需要覆盖默认失败码或
 * 声明操作员中止时，调 app_test_set_ng_code() / app_test_request_abort()。
 */
typedef struct
{
    bool (*run)(void);  /* 阶段测试入口，阻塞执行，true = 本阶段通过 */
    const char *name;   /* 阶段名，日志和上报用 */
    uint16_t ng_code;   /* 本阶段默认 NG 码，1~99 */
} app_test_stage_t;

/**
 * @brief 推进一拍流程。
 *
 * 阶段没跑完时执行当前阶段并按返回值推进（唯一推进点）；阶段跑完或失败后进入
 * 结果态，等操作键终结测试态。函数内部可能被阶段阻塞，调用周期由 app_test_task 决定。
 */
void app_test_poll(void);

/**
 * @brief FCT 流程任务入口，供 app_rtos 创建任务。
 *
 * 只有空闲和测试两个模式，起停键切换；测试模式内部是 g_stages[] 的阶段序列。
 *
 * @param p_arg 任务参数，当前未使用。
 */
void app_test_task(void *p_arg);

/**
 * @brief 覆盖本轮 NG 码
 *
 * 只给本文件的阶段函数用：返回 false 之前调用，覆盖阶段表里的默认码。
 *
 * @param code NG 码，1~99
 */
void app_test_set_ng_code(uint16_t code);

/**
 * @brief 声明操作员中止本轮
 *
 * 只给本文件的阶段函数用：等输入的阶段读到起停键时调用，随后返回 false。
 * 本轮按 NG 处理（中止码），并在当拍结束，不再等结束键。
 */
void app_test_request_abort(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_TEST_H */
