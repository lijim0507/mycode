# port examples — 共享总线移植模板

本目录保留 SPI、I2C、UART、CAN 的 `.c` 移植模板，用来参考共享总线接口的移植方式。
共享接口头文件已移到 `framework/include/`；本目录不是模块，也不参与构建。

## 它是什么，不是什么

- **是**：移植模板和接口形状参考。
- **不是**：共享接口定义的归属地。`can_port.h`、`i2c_port.h`、`spi_port.h`、`uart_port.h`
  位于 `framework/include/`，当前使用这些头文件的模块包括 `at`（UART）、
  `eeprom`（SPI）、`imu`（SPI）和 `odrive_can`（CAN）。
- **不是**：所有 `xxx_port_driver_t` 的唯一来源。`canif` 使用自带的 `canif_port_t`；
  `key`、`fct-protocol` 等模块也有各自的 port 接口。需要专用能力时定义模块自己的
  port 接口是正常做法。
- **不是**：可直接使用的驱动实现。本目录下的 `.c` 是空桩和移植模板，不会被 demo 自动编译；
  它们的存在是为了说明接口形状，不保证调用后能工作。
- **不是**：一个新模块的构建入口。不要把这些 `.c` 加入源文件列表。

## 目录内容

| 共享接口头（`framework/include/`） | 接口类型 | 能力 |
| --- | --- | --- |
| `can_port.h` | `can_port_driver_t` | init / deinit / send / receive |
| `i2c_port.h` | `i2c_port_driver_t` | init / deinit / write / read / write_read（事务级，带设备地址） |
| `spi_port.h` | `spi_port_driver_t` | init / deinit / cs_set / write / read / transceive / delay_us / delay_ms |
| `uart_port.h` | `uart_port_driver_t` | init / deinit / send / receive |

| 移植模板（本目录） | 对应接口 |
| --- | --- |
| `can_port.c` | `can_port_driver_t` |
| `i2c_port.c` | `i2c_port_driver_t` |
| `spi_port.c` | `spi_port_driver_t` |
| `uart_port.c` | `uart_port_driver_t` |

`.c` 文件是可编译的空桩和移植模板：

- 用 `CAN_DRIVER_MODE`、`UART_MODE_*`、`SPI_MODE_*` 等宏区分轮询/中断/RTOS 形态；
- 平台相关步骤（`twai_driver_install`、`HAL_CAN_Init`、`xQueueSendFromISR` 等）写在注释里；
- 函数体大多是 `return 0`，只保证结构完整，移植时按注释替换为实际调用。

## 共享接口的约定

以下约定适用于 `framework/include/` 的共享接口，不自动适用于仓库中所有专用 port：

| 约定 | 内容 |
| --- | --- |
| init 签名 | 单实例接口为 `int (*init)(void)`，不携带硬件配置参数 |
| 硬件参数 | 放在 `platform/` 下具体平台 port 实现 `.c` 顶部，用 `#ifndef` 宏定义，编译选项可覆盖 |
| 同步原语 | 接口只暴露同步调用；ISR、RingBuffer、互斥、RTOS 阻塞属于平台 port 实现内部 |
| 超时 | `receive` 等操作带 `timeout_ms`，`0` 表示非阻塞（以各头文件注释为准） |
| 返回值 | `0` 成功，负值失败；具体错误码在各头文件中说明 |
| getter | `<bus>_port_get_driver()`，返回指向静态 `const` 表的指针 |
| 依赖 | 这些头文件只 include `<stdint.h>`，不引入平台头或模块头 |

`canif` 的多实例接口使用 `int (*init)(void *ctx)`，其中 `ctx` 是实例上下文而不是硬件配置；
它是本约定在多实例场景下的变化，详见
`modules/drivers/bus/canif/include/canif_port_types.h`。

`i2c_port_driver_t` 定义的是事务层；GPIO 位带模拟 I2C 属于 `swi2c` 模块内部实现，由它包装成
`i2c_transport_t`。当前也有模块直接使用 `i2c_transport_t`（如 EEPROM、BQ40Z80），不要把两种
I2C 抽象混为同一种接口。

## 典型用法

1. 平台 port 实现共享接口，并提供自己的 getter：

```c
/* platform/mcu/esp32/esp32s3/eeprom/esp32_eeprom_port.c */
const spi_port_driver_t *eeprom_port_get_spi(void);
```

2. Core 在初始化时从 config 或 port getter 取得接口，不直接访问平台 SDK。
3. 应用/组装层取得对应的 transport/driver（通常通过模块 port 的 getter），在 config 中传入：

```c
const spi_port_driver_t *spi = eeprom_port_get_spi();

eeprom_config_t config =
{
    .type        = EEPROM_TYPE_SPI,
    .device_addr = 0,
    .page_size   = 256,
    .memory_size = 4096,
    .addr_bytes  = 2,
    .transport   = spi,
    .wp_set      = NULL,
    .delay_ms    = app_delay_ms,    /* 由应用提供，不能为 NULL */
};

eeprom_init(&config);
```

这个例子里 `config` 的字段和 lifetime 以 `eeprom.h` 为准；transport 自身的初始化由调用方负责。
其他模块的 config 结构不同，以各自公共头为准。

## 使用注意

1. **不要重复定义同名结构体。** 在模块自己的 port 头里再定义一份 `can_port_driver_t` 或
   `spi_port_driver_t`，在 C 中是不同类型；同时 include 两者的 `.c` 会冲突。
2. **不要借道其他模块的头文件拿类型。** 需要 `spi_port_driver_t` 就包含
   `framework/include/spi_port.h`，不要为了省 include 去包含某个上层模块的 port 头。
3. **头文件声明与实现分离。** 本目录的 `.c` 只是模板，不参与 demo 构建；真正项目必须提供
   唯一的 getter 实现并链接进来。
4. **示例目录不是依赖来源。** 模块只能依赖 `framework/include/` 中的共享接口或自己的
   port 接口，不能把 `examples/port_examples/` 当作生产 include 路径。
5. **区分“共享接口”和“专用接口”。** 不要仅仅为了统一外形，把 `key`、`canif` 等具有
   专用能力的接口硬塞进这里的通用表。
