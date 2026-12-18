# MODULE_DESIGN

本文件说明 `modules/` 的架构设计规范和已有模块采用的组合方式。它不维护模块清单和构建入口：
当前模块、平台 port、demo 用法见 [README.md](README.md)；AI 工作边界见
[AGENTS.md](AGENTS.md)；命名和注释格式见 [CODING_STYLE.md](CODING_STYLE.md)。

## 1. 设计定位

`modules/` 是可由实际项目按需复制的软件模块库，按 `drivers/`、`protocols/`、`services/`、
`components/`、`utils/` 分类；每个模块位于 `modules/<分类>/<模块>/`。它不是完整应用。
共享 SPI/I2C/UART/CAN 接口头位于 `framework/include/`；集成示例和移植模板位于 `examples/`。
模块设计优先满足：

- 硬件相关代码与核心逻辑分离，Core 不依赖具体平台外设。
- 公共 API 对调用方稳定，硬件细节封装在 port 层。
- 模块之间通过抽象能力组合，不直接依赖对方的硬件实现。
- 模块不强制依赖仓库内其他 demo、第三方库或应用层任务框架。
- 需要复制到另一个工程时，模块自身的文件边界清晰，依赖可以明确列出。

当前仓库同时有可构建的 demo。demo 负责板级初始化、任务创建、应用功能和模块选择；模块负责
可复用的逻辑和 port 接口。BLE、Web OTA 等功能层当前位于 ESP32 demo 内，不属于
`modules/`。

## 2. 标准三层结构

典型模块：

```text
modules/<分类>/module_name/
├── include/
│   ├── module.h             对外 API、类型、句柄、回调原型
│   └── module_config.h      编译期配置宏（按需）
├── core/
│   ├── module.c             公共 API 与状态管理
│   └── module_internal.h    模块内部类型/原型（按需，不对应用暴露）
└── port/
    └── module_port.h        port 接口、getter 声明

platform/mcu/<vendor>/<series>/module_name/
└── esp32_module_port.c      具体平台实现
```

分层职责：

| 位置 | 职责 |
| --- | --- |
| `include/` | 调用方契约：公共类型、配置结构、API 声明、回调签名和生命周期说明 |
| `core/` | 参数检查、状态机、协议解析、算法、数据流控制和并发/错误语义 |
| `port/` | 声明模块需要外部提供的硬件能力接口与 getter，不包含平台 SDK 调用 |
| `platform/` | 实现模块 port 接口，把硬件能力翻译成平台 SDK 调用，管理引脚、外设、锁和时序 |

规则：

- Core 不得包含 ESP-IDF、STM32 HAL、FreeRTOS 平台句柄等硬件相关头文件，也不得直接操作
  外设。Core 可以包含自身公共头、内部头、port 接口头、`framework/include/os/` 的 OS 接口，
  以及 C 标准库头。
- 模块 core 和 port 接口需要互斥、信号量、时间或临界区时，使用 `framework/include/os/` 的
  OS 接口，不得在模块代码里直接包含 FreeRTOS 或写 `#ifdef` 选择运行环境；运行环境差异由
  `platform/os/<runtime>/` 提供。
- 应用依赖模块公共 API，不包含 `core/` 的内部头。是否包含 `port/` 头取决于注入方式：
  编译期 getter 模式由 Core 在初始化时获取 driver，应用不需要 port；运行时 config 注入
  模式由应用/组装层取得接口并传入 config（例如 `canif_demo` 显式传入 CanIf port，EEPROM
  传入 SPI/I2C transport）。后一种情况是受控的组装依赖，不应演变成在应用里直接操作外设。
- `port/` 的 `.h` 只暴露硬件抽象接口和 getter；引脚、外设实例、时钟等默认值放在
  `platform/` 下的平台实现 `.c` 文件内部。
- 平台实现文件位于 `platform/mcu/<vendor>/<series>/<模块>/`，通常一个平台一个文件，文件内
  static 函数带平台前缀，例如 `esp32_imu_init()`、`stm32_w25q80_read()`。

当前结构并非严格统一，以下情况属于规划内的组织方式，不应强行改成标准模板：

- `isotp` 和 `uds` 是独立模块，分别位于 `protocols/isotp/` 和 `protocols/uds/`；UDS 依赖
  ISO-TP，不再通过 `can_diag/` 容器组织。
- `framework/include/` 提供共享 SPI/I2C/UART/CAN 接口头，`examples/port_examples/` 只保留
  `.c` 移植模板；两者都不是模块，也不是所有模块唯一的 port 类型来源。
- `platform/mcu/` 存放已有 MCU 平台 port 实现，`platform/os/` 存放 OS 适配；模块 `port/` 只
  保留接口头和 getter 声明。当前 STM32F1 demo 仍只接入 `utility`，不要假设
  `platform/mcu/stm32/stm32f1/` 的每个模块都已经接入工程。
- `drivers/bus/`、`drivers/devices/` 是驱动模块内部的能力分类，不是两套模块体系。
- `utility`、`sys_manager` 等纯逻辑模块没有 `port/`。
- `mqtt`、`uart` 是未完成模块，不应把它们当作可用的分层范例。
- `examples/module_examples/bq40z80/bms.c`、`bms.h` 是集成示例，不属于 `include/core/port`
  分层；移植时应按需取用，不要把它当作模块公共 API。

## 3. Port 层设计

### 3.1 函数指针驱动表与 getter

多数硬件模块用函数指针结构体描述 port 能力：

```c
typedef struct
{
    int  (*init)(void);
    int  (*deinit)(void);
    int  (*send)(const uint8_t *data, uint16_t len);
} xxx_port_driver_t;
```

具体平台实现通过 `xxx_port_get_driver()` 返回静态 `const` 表：

```c
const xxx_port_driver_t *xxx_port_get_driver(void)
{
    static const xxx_port_driver_t driver =
    {
        .init   = esp32_xxx_init,
        .deinit = esp32_xxx_deinit,
        .send   = esp32_xxx_send,
    };

    return &driver;
}
```

Core 在初始化时获取并保存驱动指针；应用不需要知道平台函数名：

```c
g_driver = xxx_port_get_driver();
if (g_driver == NULL || g_driver->init == NULL)
{
    return -1;
}
```

port 表本身是静态只读对象，不动态分配。接口函数的参数应表达数据或实例上下文，不应包含
GPIO 号、SPI host、I2C 总线号、HAL handle 等硬件配置。

### 3.2 硬件配置和 init 签名

硬件参数放在 `platform/` 下具体平台 port `.c` 顶部，通过 `#ifndef ... #define ...` 给出默认值，允许编译选项覆盖：

```c
#ifndef ISOTP_ESP32_TWAI_TX_GPIO
#define ISOTP_ESP32_TWAI_TX_GPIO    GPIO_NUM_21
#endif

static int esp32_isotp_port_init(void)
{
    /* 使用上方宏配置硬件 */
}
```

port 接口的 init 不接收硬件配置：

- 单实例端口通常是 `int (*init)(void)`。
- 多实例端口可以使用 `int (*init)(void *ctx)`；`ctx` 是 port 实例自己的上下文，不是调用方
  传入的硬件配置。实例上下文由 port 侧定义并填充，例如 `canif` 的 `canif_port_t`。
- 多实例的驱动表也可以同时接收实例上下文和其他数据参数，接口必须在 port 头写清每个参数
  的含义和生命周期。

### 3.3 两种依赖注入方式

模块的硬件能力有两种常见来源，选择依据是“模块是否拥有这份硬件能力、是否需要运行时替换或
多实例”。

1. **编译期选择 port，Core 内部取 getter**

   适合同一平台只有一个实现、模块拥有硬件资源的场景。应用不看到 driver，只调用模块 API。
   例如 `foc`、`encoder`、`fct-protocol`、`key`、`inmp441`、`ws2812` 等。

2. **运行时通过 config 注入接口**

   适合传输方式可替换、多个上层模块共享同一总线、或模块本身不拥有硬件的场景。例如：

   - `eeprom_init()` 接收 I2C transport 或 SPI driver；配置里的 `transport` 类型由
     `config->type` 决定。
   - `logger_init()` 接收日志驱动表。
   - `isotp_init()` 接收 CAN 发送函数和毫秒时钟。
   - `canif_config_t.port` 可显式指定控制器；省略时使用平台默认 getter。
   - `key_init()` 接收按键配置表，表中的回调由应用提供。

两种方式都允许存在。不要为了让所有模块“格式一致”而把已经稳定的 API 改成另一种注入方式；
新模块按是否需要替换/多实例选择，并在公共头写清依赖的生命周期。

### 3.4 共享接口类型

`framework/include/` 提供共享 SPI/I2C/UART/CAN 接口类型，当前被 `at`、`eeprom`、
`imu`、`odrive_can` 等模块使用。`examples/port_examples/` 只保留对应的 `.c` 移植模板，
不是生产依赖。使用时按实际头文件和模块 port 代码为准，不要假设每个模块都只依赖这里。

现状说明：

- `canif` 需要多实例控制器、过滤器和 bus-off 恢复能力，使用自带的 `canif_port_t`/`canif_trcv_t`
  接口，不复用 `framework/include/can_port.h` 的简单 CAN 表。
- 部分模块有专用接口（如 `key_port_driver_t`、`fct_port_driver_t`），这比把专用能力
  塞进通用表更清晰。
- `i2c_transport_t` 当前还存在历史重复定义（`swi2c.h` 与 `bq40z80_port.h` 各定义一份）。
  这是已知遗留问题；新代码不要复制同名类型。涉及两个头文件时先确认 include 关系，避免同一
  编译单元同时引入两个不同类型。

新模块需要共享能力时先查已有公共头，能复用就复用；确实需要新增总线接口时，类型名要带模块
前缀或放入清晰的共享接口头，并在设计说明中说明其用途。不要通过某个上层模块的 port 头去
借类型。

### 3.5 直接调用命名 port 函数

当能力是固定的平台服务、不需要运行时替换，而且放在函数指针表里没有实际收益时，Core 可以
直接调用 port 头中声明的命名函数。例如 UDS 的 Flash 擦写、校验、复位、通信控制和 DTC 钩子
由 `uds_port.h` 声明，应用在 demo 或产品工程中实现；Core 通过这组函数把平台动作交给应用。

允许这种做法的前提：

- 接口在 port 头中明确声明，签名不暴露平台 SDK 类型；
- 参数是地址、长度、数据或服务级信息，不是引脚、外设句柄等硬件配置；
- 函数是模块端口边界的一部分，而不是 Core 直接包含平台 SDK 或直接操作外设；
- 公共头/port 头说明调用上下文和必需实现。

不要因为存在这种例外，就在 Core 里直接写 `esp_*`、`HAL_*` 或操作 FreeRTOS 句柄。

## 4. 实例模型与初始化

### 4.1 三种常见形态

| 形态 | 状态存放 | 当前例子 | 适用场景 |
| --- | --- | --- | --- |
| 单实例 | Core 内静态 `g_` 状态 | `fct-protocol`、`inmp441`、`encoder`、`ws2812` | 硬件资源天然只有一个，模块直接使用 |
| 调用方分配 handle | handle 结构由调用方分配，配置决定 ID/缓冲区 | `canif_t`、`isotp_handle_t` | 多实例、多个 CAN 控制器/协议会话 |
| 模块持有内部句柄 | 模块内部隐藏芯片库对象 | `imu` 内部的 `icm42688_handle_t` | 对外暴露统一 API，内部封装芯片子驱动 |

单实例模块需要把“只有一份”的约束写在公共头，并提供必要的生命周期管理。多实例 handle 必须
明确调用前是否清零、哪些字段由模块维护、缓冲区由谁持有以及能否并发使用。例如 `canif_t`
要求调用方先清零，`isotp_handle_t` 使用外部传入的收发缓冲区；不要把这些差异藏起来。

### 4.2 init 签名

按配置来源选择形式，不强制所有模块使用同一种：

| 场景 | 常见签名 |
| --- | --- |
| 编译期配置、无模块级运行参数 | `int xxx_init(void)` |
| 单实例、需要模块级运行期配置 | `int xxx_init(const xxx_config_t *config)` |
| 多实例 | `int xxx_init(xxx_t *handle, const xxx_config_t *config)` |
| 多实例且配置在独立 init 中 | `int xxx_handle_init(xxx_handle_t *handle, const xxx_handle_config_t *config)` |

当前仓库中存在 `encoder_init(void)`、`key_init(const key_cfg_t *table, uint32_t count)`、
`foc_init(const foc_config_t *config)`、`canif_init(canif_t *canif, const canif_config_t *config)`
和 `isotp_handle_init(isotp_handle_t *handle, const isotp_handle_config_t *config)` 等不同形式。
公共头是最终依据，不要依据模块名或旧模板猜测。

约定：

- 配置结构只承载模块级/逻辑级配置。硬件参数留在 port 文件。缓冲区、表等大对象若只保存指针，
  必须在公共头写明生命周期；小配置可拷贝。
- 配置允许为 `NULL` 时必须在公共头明确写出默认值来源；不支持时必须检查并返回参数错误。
- 模块级 `init`/`deinit` 通常返回 `int`，新模块优先采用 `0` 成功、负值失败并在公共头列出
  具体错误含义。已有模块的协议状态码或 `0/1` 返回是历史事实，按各模块公共头处理。
- **重复调用 init 的行为没有统一“必须”语义。** 当前 `canif`、`key` 在已初始化
  时直接返回成功；`encoder`、`fct-protocol`、`inmp441`、`foc` 等会先反初始化再重新初始化。
  新模块必须选定一种行为并在公共头说明，不能依赖调用方猜测；已有模块不要为了统一而顺手
  改写。
- 建议 `deinit` 在未初始化时可安全返回成功，并释放本模块持有的硬件/锁；如果某个模块的
  deinit 不能重复调用，要在公共头声明。
- init 负责清空/建立本模块的运行状态；不创建任务。任务由应用/Runtime Integration 创建。

### 4.3 事件回调的注册方式

事件回调有两种当前形式：

- 随配置/表传入：`key_cfg_t` 中为每个按键项提供 `cb` 和 `user_data`；`canif_rx_pdu_t`、
  `canif_tx_pdu_t` 提供回调；日志驱动表也随 config 传入。
- 独立注册：`isotp_register_recv_cb()`、`at_register_urc()` 在初始化和运行之间注册回调，
  `user_data` 随注册传入。

选择哪种方式由实例生命周期和注册时机决定。新增 API 必须明确：

- 回调在哪个上下文执行（`process`/`scan` 的调用任务、ISR、接收任务等）；
- 回调期间数据指针的有效期；
- 回调是否允许阻塞、能否重入、失败如何处理；
- 传 `NULL` 是否表示取消注册，以及未初始化时的行为。

不要把“所有事件都必须独立注册”当成绝对规则，也不要反过来要求所有回调都放进 config；
以当前公共头和模块职责为准。

### 4.4 任务和并发

模块不创建 RTOS 任务，也不提供内建任务循环或 `*_task()` 入口。需要周期推进的模块提供单步入口
（是否阻塞按各模块公共头说明）：

- `canif_process()` / `isotp_process()` / `uds_process()` / `fct_process()`；
- `key_scan()` / `imu_update()` / `udisk_process()` 等函数由应用按需调用。

应用/Runtime Integration 决定使用主循环还是任务，以及周期、栈和优先级。OSAL 的任务接口只供
RTOS 侧的 Runtime Integration 使用，裸机不提供任务调度并返回 `EF_ERR_NOT_SUPPORT`；它不是
跨运行环境复用的业务契约。模块要在公共头写清线程模型：是否加锁、哪些 API 可以在 ISR 调用、
哪些 API 只能由单一 process owner 调用、配置表是否必须静态存储。例如 `canif` 的回调和
`canif_process()` 上下文不同，不能只看函数名假设线程安全。

## 5. 数据所有权和缓冲区

常见的数据归属方式：

- **模块静态缓冲区**：单实例协议栈常用，例如 UDS 自己的 ISO-TP 收发缓冲、FCT 的发帧缓冲。
  调用方用完 API 即可，不需要管理这些缓冲。
- **handle 内保存的指针**：调用方提供收发缓冲并保证生命周期，例如 ISO-TP handle、CAN
  PDU 表和配置表。
- **调用方传入缓冲区**：读写 API 由调用方提供目标内存，例如 EEPROM、W25Q80、INA226。
- **队列/环形缓冲**：用于 ISR/接收任务到应用任务的数据交接，需要明确满/空时的行为。

公共头必须说明：

- 配置表、RX/TX PDU 表、回调表是拷贝还是只保存指针；
- 指针指向的缓冲区在 init 之后是否还需要保持有效；
- 回调收到的指针只在回调期间有效，还是由模块长期持有；
- 数据被覆盖、队列满或发送未确认时返回什么结果。

## 6. 模块组合和当前链路

### 6.1 CAN 诊断链

当前实际组合关系：

```text
应用
 ├── UDS（应用实现 uds_port_* 平台钩子）
 │   └── ISO-TP handle
 │        ├── send 回调 ──> CanIf 的原始发送 API
 │        └── get_ms 回调
 ├── ISO-TP 模块级配置（应用调用 isotp_init 注入 send/get_ms）
 └── CanIf（应用周期调用 canif_process）
     ├── Rx PDU 回调 ──> uds_feed_can_message()
     └── canif_port / TWAI 控制器
```

正确初始化顺序是：

1. 应用初始化 CanIf，配置 RX/TX PDU 表并取得控制器。
2. 应用以发送函数和毫秒时钟调用 `isotp_init()`。发送函数把完整 CAN 帧交给
   `canif_transmit_raw()` 或应用自己的出口。
3. 应用调用 `uds_init()`；UDS 初始化自己的 ISO-TP handle 并注册接收回调。
4. 应用把 UDS 请求 ID 的 Rx PDU 回调接到 `uds_feed_can_message()`。
5. 应用在任务中调用 `canif_process()` 和 `uds_process()`。ISO-TP 组好的 CAN 帧通过发送回调进入
   CanIf；`canif_transmit_raw()` 只有入队结果，没有异步发送确认。CanIf 的 TX confirm 只对
   配置了 `confirm` 的 Tx PDU 生效，不能假设原始帧路径也有确认回调。

约束：

- 在这条诊断链路中，`canif` 是 CAN 控制器的入口。不要让 ISO-TP、UDS 或 demo 再初始化一份
  TWAI。
- **当前仓库还存在另一条独立 CAN 路径：** `odrive_can` 使用 `can_port_driver_t`，其 ESP32
  port 会直接调用 `twai_driver_install()`/`twai_start()`。因此 `canif` 和 `odrive_can` 不能
  同时初始化同一个 TWAI 控制器；使用 ODrive 的项目如果还需要 UDS 诊断或普通 PDU 路由，需要
  先处理控制器所有权，不能把两个模块直接并列初始化。
- 新增 CAN 上层协议优先复用 CanIf 的抽象或与应用约定的同一控制器入口，不要再增加第三份
  独立 TWAI 初始化。把 ODrive 迁移到 CanIf 属于接口级改造，必须有单独任务和调用方确认。
- UDS 的 `uds_init()` 负责自己的 ISO-TP handle，不会替代应用对 `isotp_init()` 的调用。
- 上层不直接依赖具体 TWAI/STM32 CAN 实现，而是通过 CanIf port 或应用注入的发送函数。
- 接收回调中只搬运数据和置标志；复杂解析放到 `uds_process()` 或应用任务中。

### 6.2 总线复用

`eeprom` 展示了另一种组合方式：模块不拥有 I2C/SPI 控制器，而是通过 config 接收
`i2c_transport_t` 或 `spi_port_driver_t`。上层只依赖事务能力，具体是硬件 I2C、SWI2C 还是
SPI 由应用装配。transport 的初始化/反初始化由调用方负责时，模块不会替调用方隐式操作总线。

### 6.3 芯片子驱动适配

`imu` 在 Core 内持有 `icm42688` 的 handle，并通过 adapter 把 `spi_port_driver_t` 的
`spi_send`/`spi_recv`/`cs` 操作转换成芯片库需要的接口。这样芯片驱动可以独立演化，IMU 对外
仍提供统一 API，平台细节仍在 port 层。适合接入外部协议库、旧代码或需要保持独立芯片子驱动的
场景。

## 7. 常用设计模式

| 模式 | 作用 | 当前例子 |
| --- | --- | --- |
| Driver + getter | 把硬件能力抽象为函数指针表 | `ws2812`、`w25q80`、`encoder` |
| Transport 接口 | 上层复用总线能力，不关心总线实现 | `eeprom`、`swi2c`、`odrive_can` |
| Adapter | 把项目接口适配成芯片库/外部库所需接口 | `imu` 与 `icm42688` |
| 单实例状态 | 一份硬件、一份静态状态 | `encoder`、`fct-protocol`、`inmp441` |
| Handle/实例 | 多实例、多会话状态 | `canif_t`、`isotp_handle_t` |
| Process 状态机 | 非阻塞推进协议和超时 | `canif_process()`、`isotp_process()`、`uds_process()` |
| 回调 | 异步接收、事件通知 | CAN Rx、ISO-TP 接收、AT URC、key 事件 |
| Service table | 按命令/服务号分发处理函数 | UDS 的 SID 到服务处理函数映射 |
| Ring buffer/标志位 | ISR 到任务的数据交接 | 应用层接收队列、UDS 的请求标志 |

选择依据：

- 一份硬件、一个逻辑实例、无需运行时替换：单实例 + 编译期 port。
- 需要多个控制器、多个协议会话或调用方管理内存：handle。
- 上层只需要传输能力：transport/config 注入。
- 协议需要分段、超时、流控：process 状态机 + handle。
- 接收事件需要交给上层任务：回调只置标志/搬数据，任务里做解析。
- 大量命令按编号分发：service table，避免长 `if/else` 链。

## 8. 缓冲区、轮询和回调的分工

推荐的数据流：

```text
port 接收原始数据
  -> core 校验/收包/解码
  -> 状态机判断报文是否完整
  -> 置标志或调用回调交给上层
  -> 应用/上层解析并生成响应
  -> core 组帧
  -> port 发送
```

设计要点：

- 接收回调或 ISR 中不解析复杂协议、不写 Flash、不阻塞等待。
- 超时判断使用注入的毫秒时钟或 port 的 tick，不在 Core 调用平台 `esp_timer`/HAL tick。
- 一次 process 只推进有限工作（例如受限的接收帧数和发送队列处理量），避免长期占用任务。
- 错误状态（bus-off、发送失败、队列满、存储失败）要能从公共 API 或状态结构中观察，不能
  只静默丢弃。

## 9. 新模块模板

新增硬件模块时优先按以下结构开始：

```text
modules/<分类>/module_name/
├── include/module_name.h
├── include/module_name_config.h     如需要编译期配置
├── core/module_name.c
└── port/module_name_port.h

platform/mcu/<vendor>/<series>/module_name/
└── esp32_module_name_port.c
```

实施步骤：

1. 先确认模块是否真的需要硬件 port；纯算法放在 Core，无 port。
2. 在公共头定义配置、handle、回调、状态和错误返回，写清生命周期/并发语义。
3. 把引脚、外设实例、时钟、HAL handle 放 `platform/` 下具体平台 port `.c` 的 `#ifndef`
   宏里；port 的 init 不接硬件配置。
4. Core 只通过 port getter、port 头声明的命名服务或 config 注入的接口访问硬件。
5. 需要接入 ESP32 demo 时，再加 `common/manifests/<模块名>.cmake` 和 `DEMO_MODULES` 条目；
   不要为模块单独创建 CMakeLists，也不要把模块随意加入其他 demo。
6. 只有用户要求时才补 README；模块公共头注释和必要文档要随 API 一起更新。

新模块默认不引入动态内存、全局可变状态、后台任务和外部依赖。确实需要时，先确认现有模块的
生命周期和复制到其他工程的成本。

## 10. 演进和兼容

本仓库历史较长，存在以下合理差异：

- 有的模块使用编译期 port getter，有的使用 config 注入；有的模块两种都用。
- 有的模块首次实现较早，返回码、init 重复调用行为和类型命名不完全统一。
- 部分公共接口类型来自 `framework/include/`，部分模块有专用接口；`i2c_transport_t` 仍有
  历史重复定义。
- CAN 控制器目前不是单一所有者：`canif` 拥有通用 CAN 接口层的 port，`odrive_can` 仍保留
  自己的 `can_port_driver_t` 和 TWAI port。后者是现状，不是新模块的模板。
- 早期模块、demo 功能层和 `examples/` 中的集成示例不完全遵循三层模板。

处理原则：

1. 新代码遵守本文件；旧代码修改时保持原有 API 和模块局部风格。
2. 不在无关任务中迁移注入方式、重命名接口或统一所有错误码。
3. 需要破坏性变更时，由用户明确要求，并同步更新调用方、demo、清单和文档。
4. 发现文档与代码不一致时，先以当前代码和公共头确认现状，再更新对应文档；不要用假设补齐
   缺失信息。
5. 共享类型的最终解释权在对应的公共头：公共头定义接口，`platform/` 下的 port 实现定义
   平台行为，应用负责组装和生命周期。
