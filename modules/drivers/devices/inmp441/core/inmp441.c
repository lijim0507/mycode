/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "inmp441.h"
#include "inmp441_port.h"

#include <stdbool.h>
#include <stddef.h>

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* 每个 I2S 采样帧包含左右两个 slot */
#define INMP441_FRAME_SLOTS         2U

#if INMP441_SAMPLE_RATE_HZ == 0
#error "INMP441_SAMPLE_RATE_HZ must be greater than 0"
#endif

#if INMP441_CONV_CHUNK_FRAMES == 0
#error "INMP441_CONV_CHUNK_FRAMES must be greater than 0"
#endif

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

static int inmp441_read_raw_frames(uint32_t frame_count, uint32_t timeout_ms,
                                   uint32_t *frames_read);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

static const inmp441_port_driver_t *g_port;        /* 当前平台 I2S 驱动 */
static bool                         g_initialized; /* 模块初始化标志 */

/* 左右交错原始数据缓冲，默认 256 帧约 2KB，放在 BSS，避免占用调用方栈空间 */
static int32_t                      g_conv_buf[INMP441_CONV_CHUNK_FRAMES * INMP441_FRAME_SLOTS];

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  初始化 INMP441 模块
 *
 * @return 0: 成功, -2: port 驱动无效, -3: I2S 硬件初始化失败
 */
int inmp441_init(void)
{
    const inmp441_port_driver_t *driver;

    /* 校验 port 是否实现必需接口 */
    driver = inmp441_port_get_driver();
    if (driver == NULL || driver->init == NULL || driver->read == NULL)
    {
        return -2;
    }

    /* 重复初始化时先释放旧资源 */
    if (g_initialized)
    {
        inmp441_deinit();
    }

    /* I2S 通道创建或配置失败 */
    if (driver->init() != 0)
    {
        return -3;
    }

    /* 保存驱动并标记初始化完成 */
    g_port = driver;
    g_initialized = true;
    return 0;
}

/**
 * @brief  反初始化 INMP441 模块
 *
 * @return 0: 成功
 */
int inmp441_deinit(void)
{
    /* 未初始化时无需释放 */
    if (!g_initialized)
    {
        return 0;
    }

    /* 释放 port 层 I2S 资源 */
    if (g_port != NULL && g_port->deinit != NULL)
    {
        g_port->deinit();
    }

    /* 清空状态，允许重新初始化 */
    g_port = NULL;
    g_initialized = false;
    return 0;
}

/**
 * @brief  读取左右声道的 24bit 原始采样
 *
 * @param  left        左声道输出缓冲区
 * @param  right       右声道输出缓冲区
 * @param  frame_count 期望读取的帧数
 * @param  timeout_ms  单次底层读取的超时时间（ms）
 * @param  frames_read 实际读取的帧数，可为 NULL
 * @return 0: 成功, -1: 参数错误或未初始化, -4: I2S 读取失败或超时
 */
int inmp441_read(int32_t *left, int32_t *right, uint32_t frame_count,
                 uint32_t timeout_ms, uint32_t *frames_read)
{
    uint32_t total = 0;

    /* 先清零，失败时调用方也能拿到实际读取数 0 */
    if (frames_read != NULL)
    {
        *frames_read = 0;
    }

    /* 参数与初始化状态检查 */
    if (!g_initialized || left == NULL || right == NULL || frame_count == 0)
    {
        return -1;
    }

    /* 按内部缓冲大小分块读取，直到填满或底层无数据 */
    while (total < frame_count)
    {
        uint32_t chunk = frame_count - total;
        uint32_t got = 0;
        int      ret;

        /* 单次读取不能超过转换缓冲容量 */
        if (chunk > INMP441_CONV_CHUNK_FRAMES)
        {
            chunk = INMP441_CONV_CHUNK_FRAMES;
        }

        /* 先读左右交错的 32bit slot 原始数据 */
        ret = inmp441_read_raw_frames(chunk, timeout_ms, &got);
        if (ret != 0)
        {
            if (frames_read != NULL)
            {
                *frames_read = total;
            }
            return ret;
        }

        /* 按帧时序拆分 L/R，并去掉 32bit slot 的低 8 位 */
        for (uint32_t i = 0; i < got; i++)
        {
            left[total + i]  = g_conv_buf[i * INMP441_FRAME_SLOTS + 0U] >> 8;
            right[total + i] = g_conv_buf[i * INMP441_FRAME_SLOTS + 1U] >> 8;
        }

        total += got;

        /* 没有读到新数据时退出，避免死循环 */
        if (got == 0)
        {
            break;
        }
    }

    if (frames_read != NULL)
    {
        *frames_read = total;
    }

    return 0;
}

/**
 * @brief  读取左右声道的 16bit PCM 采样
 *
 * @param  left        左声道输出缓冲区
 * @param  right       右声道输出缓冲区
 * @param  frame_count 期望读取的帧数
 * @param  timeout_ms  单次底层读取的超时时间（ms）
 * @param  frames_read 实际读取的帧数，可为 NULL
 * @return 0: 成功, -1: 参数错误或未初始化, -4: I2S 读取失败或超时
 */
int inmp441_read_int16(int16_t *left, int16_t *right, uint32_t frame_count,
                       uint32_t timeout_ms, uint32_t *frames_read)
{
    uint32_t total = 0;

    /* 先清零，失败时调用方也能拿到已转换数量 */
    if (frames_read != NULL)
    {
        *frames_read = 0;
    }

    /* 参数与初始化状态检查 */
    if (!g_initialized || left == NULL || right == NULL || frame_count == 0)
    {
        return -1;
    }

    /* 按内部缓冲大小分块读取，直到填满或底层无数据 */
    while (total < frame_count)
    {
        uint32_t chunk = frame_count - total;
        uint32_t got = 0;
        int      ret;

        /* 单次读取不能超过转换缓冲容量 */
        if (chunk > INMP441_CONV_CHUNK_FRAMES)
        {
            chunk = INMP441_CONV_CHUNK_FRAMES;
        }

        /* 先读左右交错的 32bit slot 原始数据 */
        ret = inmp441_read_raw_frames(chunk, timeout_ms, &got);
        if (ret != 0)
        {
            if (frames_read != NULL)
            {
                *frames_read = total;
            }
            return ret;
        }

        /* 按帧时序拆分 L/R，24bit 转 16bit */
        for (uint32_t i = 0; i < got; i++)
        {
            left[total + i]  = (int16_t)(g_conv_buf[i * INMP441_FRAME_SLOTS + 0U] >> 16);
            right[total + i] = (int16_t)(g_conv_buf[i * INMP441_FRAME_SLOTS + 1U] >> 16);
        }

        total += got;

        /* 没有读到新数据时退出，避免死循环 */
        if (got == 0)
        {
            break;
        }
    }

    if (frames_read != NULL)
    {
        *frames_read = total;
    }

    return 0;
}

/**
 * @brief  将单声道 24bit 原始采样转换为 16bit PCM
 *
 * @param  raw          原始采样缓冲区
 * @param  pcm          输出缓冲区
 * @param  sample_count 采样数
 */
void inmp441_raw_to_int16(const int32_t *raw, int16_t *pcm, uint32_t sample_count)
{
    /* 空指针保护 */
    if (raw == NULL || pcm == NULL)
    {
        return;
    }

    /* 24bit 转 16bit，丢弃低 8 位 */
    for (uint32_t i = 0; i < sample_count; i++)
    {
        pcm[i] = (int16_t)(raw[i] >> 8);
    }
}

/**
 * @brief  获取当前配置的采样率
 *
 * @return 采样率（Hz）
 */
uint32_t inmp441_get_sample_rate(void)
{
    return INMP441_SAMPLE_RATE_HZ;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief  读取左右交错的原始帧到内部缓冲
 *
 * @param  frame_count 期望读取的帧数，不得超过 INMP441_CONV_CHUNK_FRAMES
 * @param  timeout_ms  读取超时（ms）
 * @param  frames_read 实际读取的帧数，可为 NULL
 * @return 0: 成功, -4: I2S 读取失败或超时
 */
static int inmp441_read_raw_frames(uint32_t frame_count, uint32_t timeout_ms,
                                   uint32_t *frames_read)
{
    uint32_t raw_count = 0;
    uint32_t frames = 0;
    int      ret;

    /* 每帧读取左右两个 32bit slot */
    ret = g_port->read(g_conv_buf, frame_count * INMP441_FRAME_SLOTS,
                       timeout_ms, &raw_count);
    if (ret != 0)
    {
        if (frames_read != NULL)
        {
            *frames_read = 0;
        }
        return -4;
    }

    /* raw_count 是交错采样数，除以 2 得到完整帧数 */
    frames = raw_count / INMP441_FRAME_SLOTS;
    if (frames > frame_count)
    {
        frames = frame_count;
    }

    if (frames_read != NULL)
    {
        *frames_read = frames;
    }

    return 0;
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/