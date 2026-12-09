
#ifndef __EEPROM_H_
#define __EEPROM_H_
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

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

typedef struct i2c_transport i2c_transport_t;

/**
 * @brief  EEPROM 接口类型
 */
typedef enum {
    EEPROM_TYPE_I2C = 0,
    EEPROM_TYPE_SPI,
} eeprom_type_t;

/**
 * @brief  EEPROM 设备配置（I2C / SPI 统一）
 * @note   支持 24Cxx 系列（I2C）及 25LCxx 系列（SPI）
 *         SPI 路径使用统一的 spi_port_driver_t（参见 modules/port demo/spi_port.h）
 */
typedef struct {
    eeprom_type_t type;
    uint8_t       device_addr;
    uint16_t      page_size;
    uint32_t      memory_size;
    uint8_t       addr_bytes;
    const void   *transport;   /* I2C: i2c_transport_t*, SPI: spi_port_driver_t* */
    void         (*wp_set)(uint8_t level);
    void         (*delay_ms)(uint32_t ms);
} eeprom_config_t;

/****************************************************************************/
/*                      Exproted Variables                                  */
/****************************************************************************/

/****************************************************************************/
/*                      Exproted Functions                                  */
/****************************************************************************/

/**
 * @brief  初始化 EEPROM 模块
 * @param  config EEPROM 设备配置（transport 字段按 type 解释）：
 *                - EEPROM_TYPE_I2C: (const i2c_transport_t *)
 *                - EEPROM_TYPE_SPI: (const spi_port_driver_t *)
 * @return 0: 成功, -1: 参数错误, -2: transport 无效
 */
int  eeprom_init(const eeprom_config_t *config);

/**
 * @brief  反初始化 EEPROM 模块
 * @return 0: 成功
 */
int  eeprom_deinit(void);

/**
 * @brief  从 EEPROM 读取数据（随机地址读取）
 * @param  address  起始地址
 * @param  data     读取数据缓冲区
 * @param  size     读取字节数
 * @return 0: 成功, -1: 参数错误, -2: 未初始化, -3: 从机 NACK
 * @note   自动处理页边界，支持跨页读取
 */
int  eeprom_read_bytes(uint32_t address, uint8_t *data, uint16_t size);

/**
 * @brief  向 EEPROM 写入数据（页写入）
 * @param  address  起始地址
 * @param  data     写入数据缓冲区
 * @param  size     写入字节数
 * @return 0: 成功, -1: 参数错误, -2: 未初始化, -3: 从机 NACK / SPI 写入超时
 * @note   自动处理页边界
 *         I2C: 每页写入后等待固定写周期（delay_ms(5)）
 *         SPI: 轮询状态寄存器 WIP 位直到写入完成（超时 10ms）
 */
int  eeprom_write_bytes(uint32_t address, const uint8_t *data, uint16_t size);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
