# port demo — 底层总线接口类型定义

本目录是仓库内**所有 `xxx_port_driver_t` 类型的唯一来源**。它定义各模块 core 注入底层
驱动时使用的接口形状，让 SPI / I2C / CAN / UART 的抽象在每个模块里长得一样，而不是
每个模块各定义一份私有结构体。

配套设计说明见 `docs/superpowers/specs/2026-08-10-port-demo-design.md`。

## 它是什么，不是什么

- **是**：接口规范。每个模块的 `core/` 通过这里的 typedef 接收驱动指针，不关心底层是
  ESP32 还是 STM32，也不关心是轮询、中断还是 RTOS 队列。
- **不是**：驱动实现。目录下的 `.c` 是可编译的空桩和移植模板，不会被任何 demo 构建收录；
  demo 只把本目录加入 include 路径（见 `demo/esp32s3_demo/common/manifests/port_if.cmake`）。

因此在 demo 里调用 `xxx_port_get_driver()` 能编过但会链接失败，这是预期行为——真正的
实现在各模块自己的 `port/` 目录，或由使用者从这里的 `.c` 复制改写。

## 目录内容

| 文件 | 接口类型 | 能力 |
|---|---|---|
| `can_port.h` | `can_port_driver_t` | init / deinit / send / receive |
| `i2c_port.h` | `i2c_port_driver_t` | init / deinit / write / read / write_read（传输层，带设备地址） |
| `spi_port.h` | `spi_port_driver_t` | init / deinit / cs_set / write / read / transceive / delay_us / delay_ms |
| `uart_port.h` | `uart_port_driver_t` | init / deinit / send / receive |

## 统一约定

| 约定 | 内容 |
|---|---|
| init 签名 | 一律 `int (*init)(void)`，不携带硬件配置参数 |
| 硬件参数 | 放在具体 port 实现的 `.c` 顶部，用 `#ifndef` 宏定义，编译选项可覆盖 |
| 同步原语 | 接口只暴露同步调用；ISR / RingBuffer / 互斥 / RTOS 阻塞属于 port 实现内部 |
| 超时 | 所有 `receive` 带 `timeout_ms`，`0` 表示非阻塞 |
| 返回值 | `0` 成功，负值失败；各头文件注释里写明了具体错误码含义 |
| getter | `<bus>_port_get_driver()`，返回指向静态 `const` 表的指针 |
| 依赖 | 头文件只 include `<stdint.h>`，不引入任何平台头或模块头 |

`i2c_port_driver_t` 定义的是**事务层**；GPIO 位带模拟 I2C 属于 `swi2c` 模块内部实现，
由它包装成 `i2c_transport_t`，不出现在本目录。

## `.c` 文件的定位

四个 `.c` 是**移植模板**，不是可直接使用的驱动：

- 用 `CAN_DRIVER_MODE`、`UART_MODE_*`、`SPI_MODE_*` 等宏区分轮询 / 中断 / RTOS 三种形态；
- 平台相关步骤（`twai_driver_install`、`HAL_CAN_Init`、`xQueueSendFromISR` 等）写在注释里，
  移植时按注释替换为实际调用；
- 函数体目前是空桩（`return 0`），只保证结构完整、可编译。

## 典型用法

三步，类型始终来自本目录：

```c
/* 1. 模块 port 实现接口并提供 getter */
/* modules/eeprom/port/esp32_eeprom_port.c */
#include "spi_port.h"

static const spi_port_driver_t driver =
{
    .init          = esp32_spi_init,
    .deinit        = esp32_spi_deinit,
    .cs_set        = esp32_spi_cs_set,
    .spi_write     = esp32_spi_write,
    .spi_read      = esp32_spi_read,
    .spi_transceive = esp32_spi_transceive,
    .delay_us      = esp32_delay_us,
    .delay_ms      = esp32_delay_ms,
};

const spi_port_driver_t *eeprom_port_get_driver(void) { return &driver; }

/* 2. 模块 core 从 config 取传输接口 */
int eeprom_init(const eeprom_config_t *config);

/* 3. 应用层把 port 指针放进 config */
eeprom_config_t config = {
    .type      = EEPROM_TYPE_SPI,
    .transport = eeprom_port_get_driver(),
    /* 其余字段按器件填写 */
};
eeprom_init(&config);
```

## 使用注意

1. **不要重复定义同名结构体。** 在模块自己的 port 头里再写一份 `typedef struct { ... } can_port_driver_t;`
   在 C 里是两个不同类型，任何同时 include 两者的 `.c` 都会编译报错。需要类型时直接
   include 本目录对应的 `*_port.h`。
2. **不要借道其他模块的头文件拿类型。** 例如为了 `can_port_driver_t` 去 include 某个上层模块的
   port 头，会形成"类型定义藏在别人的实现里"的隐式依赖，编译顺序一变就断。
3. **getter 只有声明。** 本目录不提供实现，项目里必须有一处真正的 `xxx_port_get_driver()`，
   否则链接期报 undefined reference。
4. **目录名含空格。** 作为 include 路径使用时必须加引号；CMake 中作为字符串变量传递即可，
   不要手工拼接进命令行。
