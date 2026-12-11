#ifndef __APP_RTOS_H
#define __APP_RTOS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

    /**
     * @brief 创建互斥锁并启动各任务。
     *
     * 任务和锁只在这里创建，业务模块只提供任务入口。
     */
    void app_rtos_start(void);

    /**
     * @brief 获取 FCT 上报互斥锁。
     *
     * app_fct 的工位状态和组帧缓冲会被测试任务（开轮/判定/日志）和上报任务
     * （周期快照）同时访问，两边的 app_fct_* 调用都在本锁内完成。锁在
     * app_rtos_start() 里创建，未创建成功时降级为不加锁。
     */
    void app_rtos_fct_lock(void);

    /**
     * @brief 释放 FCT 上报互斥锁。
     */
    void app_rtos_fct_unlock(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_RTOS_H */
