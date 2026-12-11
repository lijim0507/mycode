#include <stdbool.h>
#include <stdint.h>

#include "driver/uart.h"

#include "common/board.h"

#include "drv_fct.h"

/* 发送环形缓冲按协议单行上限配置，整帧写入时不阻塞调用方 */
#define FCT_UART_TX_BUF_SIZE 1024U

/* 驱动要求的最小接收缓冲；本模块不接收，只装驱动用 */
#define FCT_UART_RX_BUF_SIZE 256U

/** 串口驱动是否已安装 */
static bool g_initialized;

/**
 * @brief 初始化上位机通信串口
 *
 * @return 0 成功；-1 串口参数配置失败；-2 引脚设置失败；-3 驱动安装失败
 */
int32_t drv_fct_init(void)
{
    const uart_config_t uart_config = {
        .baud_rate = DRV_FCT_UART_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    /* 重复初始化时先释放旧驱动，避免安装冲突 */
    if (g_initialized)
    {
        (void)uart_driver_delete(DRV_FCT_UART_PORT);
        g_initialized = false;
    }

    if (uart_param_config(DRV_FCT_UART_PORT, &uart_config) != ESP_OK)
    {
        return -1;
    }

    /* 接收脚一并设置，保证与板级接线表一致；本模块只用 TX */
    if (uart_set_pin(DRV_FCT_UART_PORT, DRV_FCT_UART_TX_GPIO, DRV_FCT_UART_RX_GPIO, UART_PIN_NO_CHANGE,
                     UART_PIN_NO_CHANGE) != ESP_OK)
    {
        return -2;
    }

    if (uart_driver_install(DRV_FCT_UART_PORT, FCT_UART_RX_BUF_SIZE, FCT_UART_TX_BUF_SIZE, 0, NULL, 0) != ESP_OK)
    {
        return -3;
    }

    g_initialized = true;

    return 0;
}

/**
 * @brief 反初始化上位机通信串口
 *
 * @return 0 成功
 */
int32_t drv_fct_deinit(void)
{
    /* 未初始化时无需释放 */
    if (!g_initialized)
    {
        return 0;
    }

    (void)uart_driver_delete(DRV_FCT_UART_PORT);
    g_initialized = false;

    return 0;
}

/**
 * @brief 发送一帧完整报文
 *
 * @param p_data 报文字节，含行尾 CRLF
 * @param len 报文长度，单位：字节
 * @return 0 成功；-1 未初始化或参数非法；-2 写入长度不完整
 */
int32_t drv_fct_send(const uint8_t *p_data, uint32_t len)
{
    int32_t written;

    if (!g_initialized || (p_data == NULL) || (len == 0U))
    {
        return -1;
    }

    written = uart_write_bytes(DRV_FCT_UART_PORT, p_data, len);

    /* 写入不完整视为失败，避免上位机收到半帧 */
    if (written != (int32_t)len)
    {
        return -2;
    }

    return 0;
}
