/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "inmp441_demo.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_log.h"

#include "os/os_task.h"
#include "os/os_time.h"

#include "inmp441.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/
#define TAG                         "INMP441_DEMO"

#define INMP441_DEMO_TASK_STACK     6144        /* 双声道缓冲 + 浮点计算 */
#define INMP441_DEMO_TASK_PRIO      4           /* 低于 BLE/心跳任务 */
#define INMP441_DEMO_CHUNK_FRAMES   512U        /* 单次读取帧数，16kHz 约 32ms */
#define INMP441_DEMO_LOG_FRAMES     INMP441_SAMPLE_RATE_HZ /* 约每秒统计一次 */
#define INMP441_DEMO_ERROR_DELAY_MS 1000U       /* 读取失败后的退避时间 */

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/
static void inmp441_demo_task(void *param);
static void inmp441_demo_accumulate(const int16_t *samples, uint32_t count,
                                    int64_t *sum_squares, int32_t *peak);

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  启动 INMP441 演示
 *
 * @return 0: 成功, -1: inmp441_init 失败, -2: 任务创建失败
 */
int inmp441_demo_start(void)
{
    int rc;

    rc = inmp441_init();
    if (rc != 0)
    {
        ESP_LOGE(TAG, "inmp441_init failed: %d", rc);
        return -1;
    }

    os_task_config_t task_cfg = {
        .name = "inmp441",
        .entry = inmp441_demo_task,
        .arg = NULL,
        .stack_size = INMP441_DEMO_TASK_STACK,
        .priority = INMP441_DEMO_TASK_PRIO,
    };
    if (os_task_create(&task_cfg) != EF_OK)
    {
        ESP_LOGE(TAG, "create inmp441 task failed");
        inmp441_deinit();
        return -2;
    }

    return 0;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief  INMP441 双声道采集任务
 *
 * 连续读取左右声道 16bit PCM，累计约一秒的帧数后分别计算两路 RMS 和峰值。
 *
 * @param  param 未使用
 */
static void inmp441_demo_task(void *param)
{
    int16_t  left[INMP441_DEMO_CHUNK_FRAMES];
    int16_t  right[INMP441_DEMO_CHUNK_FRAMES];
    int64_t  sum_squares_left = 0;
    int64_t  sum_squares_right = 0;
    int32_t  peak_left = 0;
    int32_t  peak_right = 0;
    uint32_t sum_frames = 0;

    (void)param;

    ESP_LOGI(TAG, "stereo capture started: %lu Hz",
             (unsigned long)inmp441_get_sample_rate());

    for (;;)
    {
        uint32_t got = 0;
        int      rc;

        rc = inmp441_read_int16(left, right, INMP441_DEMO_CHUNK_FRAMES,
                                INMP441_READ_TIMEOUT_MS, &got);
        if (rc != 0)
        {
            ESP_LOGW(TAG, "read failed: %d, got=%lu", rc, (unsigned long)got);
            os_time_delay_ms(INMP441_DEMO_ERROR_DELAY_MS);
            continue;
        }

        if (got == 0)
        {
            os_time_delay_ms(INMP441_DEMO_ERROR_DELAY_MS);
            continue;
        }

        inmp441_demo_accumulate(left, got, &sum_squares_left, &peak_left);
        inmp441_demo_accumulate(right, got, &sum_squares_right, &peak_right);
        sum_frames += got;

        if (sum_frames >= INMP441_DEMO_LOG_FRAMES)
        {
            float rms_left = sqrtf((float)sum_squares_left / (float)sum_frames);
            float rms_right = sqrtf((float)sum_squares_right / (float)sum_frames);

            ESP_LOGI(TAG, "L rms=%.0f peak=%ld | R rms=%.0f peak=%ld",
                     rms_left, (long)peak_left, rms_right, (long)peak_right);

            sum_squares_left = 0;
            sum_squares_right = 0;
            peak_left = 0;
            peak_right = 0;
            sum_frames = 0;
        }
    }
}

/**
 * @brief  累计一个声道的平方和与峰值
 *
 * @param  samples     16bit PCM 采样
 * @param  count       采样数
 * @param  sum_squares 平方和累加器
 * @param  peak        峰值累加器
 */
static void inmp441_demo_accumulate(const int16_t *samples, uint32_t count,
                                    int64_t *sum_squares, int32_t *peak)
{
    for (uint32_t i = 0; i < count; i++)
    {
        int32_t value = samples[i];
        int32_t magnitude = (value < 0) ? -value : value;

        if (magnitude > *peak)
        {
            *peak = magnitude;
        }

        *sum_squares += (int64_t)value * (int64_t)value;
    }
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/