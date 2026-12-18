#ifndef __INMP441_H_
#define __INMP441_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>

#include "inmp441_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/*
 * 返回值约定：
 *    0: 成功
 *   -1: 参数错误或模块未初始化
 *   -2: port 驱动无效
 *   -3: I2S 硬件初始化失败
 *   -4: I2S 读取失败或超时
 */

/**
 * @brief  初始化 INMP441 模块
 *
 * 内部调用 inmp441_port_get_driver() 获取平台 I2S 驱动，固定按立体声
 * 模式接收 I2S 帧中的左右两个 slot。采样率和引脚由配置及 port 层决定。
 *
 * @return 0: 成功, -2: port 驱动无效, -3: I2S 硬件初始化失败
 * @note   模块为单实例，重复调用会先反初始化。
 */
int inmp441_init(void);

/**
 * @brief  反初始化 INMP441 模块
 *
 * @return 0: 成功
 */
int inmp441_deinit(void);

/**
 * @brief  读取左右声道的 24bit 原始采样
 *
 * @param  left        左声道输出缓冲区，长度至少 frame_count
 * @param  right       右声道输出缓冲区，长度至少 frame_count
 * @param  frame_count 期望读取的帧数（每帧包含左右各一个采样）
 * @param  timeout_ms  单次底层读取的超时时间（ms），0 表示不等待
 * @param  frames_read 实际读取的帧数，可为 NULL
 * @return 0: 成功, -1: 参数错误或模块未初始化, -4: I2S 读取失败或超时
 * @note   I2S 一帧固定包含 L/R 两个 slot，接收端按帧时序把两个 slot
 *         分别写入 left/right。两只 INMP441 的 L/R 引脚接反后分别驱动
 *         两个 slot；单麦时只有一路数据有效。
 *         每个采样为 24bit 补码值，符号扩展至 int32，范围 -8388608 ~ 8388607。
 *         超时时 frames_read 可能小于 frame_count。
 */
int inmp441_read(int32_t *left, int32_t *right, uint32_t frame_count,
                 uint32_t timeout_ms, uint32_t *frames_read);

/**
 * @brief  读取左右声道的 16bit PCM 采样
 *
 * @param  left        左声道输出缓冲区，长度至少 frame_count
 * @param  right       右声道输出缓冲区，长度至少 frame_count
 * @param  frame_count 期望读取的帧数（每帧包含左右各一个采样）
 * @param  timeout_ms  单次底层读取的超时时间（ms），0 表示不等待
 * @param  frames_read 实际读取的帧数，可为 NULL
 * @return 0: 成功, -1: 参数错误或模块未初始化, -4: I2S 读取失败或超时
 * @note   内部按 INMP441_CONV_CHUNK_FRAMES 分块读取，将 24bit 数据右移
 *         16 位转换为 16bit。超时时 frames_read 可能小于 frame_count。
 *         内部使用静态转换缓冲，不支持多任务并发调用。
 */
int inmp441_read_int16(int16_t *left, int16_t *right, uint32_t frame_count,
                       uint32_t timeout_ms, uint32_t *frames_read);

/**
 * @brief  将单声道 24bit 原始采样转换为 16bit PCM
 *
 * @param  raw          原始采样缓冲区
 * @param  pcm          输出缓冲区
 * @param  sample_count 采样数
 * @note   raw 应为 24bit 符号扩展值；输入缓冲区与输出缓冲区不能重叠。
 */
void inmp441_raw_to_int16(const int32_t *raw, int16_t *pcm, uint32_t sample_count);

/**
 * @brief  获取当前配置的采样率
 *
 * @return 采样率（Hz）
 */
uint32_t inmp441_get_sample_rate(void);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/