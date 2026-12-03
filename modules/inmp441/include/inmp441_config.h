#ifndef __INMP441_CONFIG_H_
#define __INMP441_CONFIG_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* 以下为编译期配置，可在编译选项中用 -D 覆盖 */

/* I2S 采样率（Hz），每个采样帧包含左右两个 slot */
#ifndef INMP441_SAMPLE_RATE_HZ
#define INMP441_SAMPLE_RATE_HZ          16000U
#endif

/* 默认读取超时（ms），供调用方作为 inmp441_read() 的 timeout_ms 参数 */
#ifndef INMP441_READ_TIMEOUT_MS
#define INMP441_READ_TIMEOUT_MS         1000U
#endif

/* 每次转换的帧数（每帧左右各一个采样），默认 256 帧约 2KB BSS */
#ifndef INMP441_CONV_CHUNK_FRAMES
#define INMP441_CONV_CHUNK_FRAMES       256U
#endif

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/