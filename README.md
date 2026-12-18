# mycode — 嵌入式软件框架与模块库

本仓库用于积累可复用的嵌入式软件模块，主要面向 ESP-IDF / ESP32（FreeRTOS），部分模块带有
STM32 port。共享总线接口头集中在 `framework/include/`，可复用模块按软件能力分类放在
`modules/`；仓库同时提供 ESP32-S3 和 STM32F1 两个 demo，以及 `examples/` 下的集成和移植参考。

**模块库不是固件工程。** 不要期望一次编译整个 `modules/`；实际参与编译的是 demo 在
`DEMO_MODULES` 中选中的模块。当前没有自动化测试，验证主要依赖 demo 构建和上板检查。

## 当前状态

- `framework/include/` 提供 SPI/I2C/UART/CAN 共享接口头、OS 抽象接口和统一错误码；
  `platform/mcu/` 存放各 MCU 平台 port 实现，`platform/os/` 存放 OS 适配；模块的 `port/` 只保留
  接口头和 getter 声明。
  FreeRTOS OS 实现在 `platform/os/freertos/`，已接入 ESP32 demo；baremetal 实现已在
  `platform/os/baremetal/`，ST 平台后端在 `platform/mcu/stm32/stm32f1/os/` 并接入 STM32F1 demo。
  ESP32 demo 应用层的任务创建、延时和 BLE 日志互斥锁也通过 `os_task`、`os_time`、`os_mutex` 接口。
- `modules/` 按 `drivers/`、`protocols/`、`services/`、`components/`、`utils/` 分类，
  模块完成度不同；`mqtt`、`uart` 仍是未完成代码。
- `examples/` 存放 port 移植模板、BQ40Z80 集成示例和 service-table 参考代码，它们不是模块。
- `demo/esp32s3_demo/` 是 ESP-IDF 5.x 工程，可构建、烧录和监视。
- `demo/stm32f1_demo/` 是 Keil MDK + STM32F1 HAL 裸机工程；模块当前只接入了 `utility`，
  Keil 工程已包含 `platform/os/baremetal` 的 OS 适配和 STM32F1 平台后端。
  部分 STM32 port 面向 F4/H7 HAL，不能直接用于 F1，移植前先确认 port 文件里的 HAL 系列。
- BLE 和 Web OTA 是 **ESP32 demo 内的功能层**（`main/ble/`、`main/web_ota/`），不是
  `modules/` 下的模块。仓库中不存在 `modules/ble/`、`modules/ble_log/`。
- `reference/` 是第三方参考实现，不是本项目代码，默认只读。
- `docs/superpowers/` 保存历史设计与计划，可能与当前实现不一致，不作为现行规范。

## 目录

```text
framework/
  include/
    ef_error.h           框架统一错误码
    os/                  OS 抽象接口（task/mutex/sem/time/critical 等）
    *_port.h             共享总线接口头（SPI/I2C/UART/CAN）
modules/                 可复用软件模块
  drivers/
    bus/                 canif、swi2c、uart
    devices/             bq40z80、eeprom、ina226、inmp441、w25q80
    encoder/
  protocols/             at、fct-protocol、isotp、uds、mqtt
  services/              log-lib、sys_manager、udisk
  components/            control/foc、imu、key、odrive_can、ws2812
  utils/                 utility
examples/
  port_examples/         共享总线 .c 移植模板
  module_examples/
    bq40z80/             BQ40Z80 集成示例
  service_table/         RTOS service-table 参考代码
platform/
  mcu/
    esp32/esp32s3/         ESP32-S3 port 实现
    stm32/stm32f1/         STM32F1 port 实现
    stm32/stm32f4/         STM32F4 port 实现
    stm32/stm32h7/         STM32H7 port 实现
    stm32/common/          STM32 USB Host/FatFS 适配
  os/baremetal/            裸机 OS 适配
  os/freertos/             FreeRTOS OS 适配
  README.md               平台适配边界和目录说明
demo/
  esp32s3_demo/          ESP-IDF 示例；CMake 清单式接入 modules
  stm32f1_demo/          Keil MDK 示例；手动接入 modules
reference/               第三方参考实现（MultiButton、lwbtn 等）
docs/
  architecture/          框架整体架构规范
  specs/                 模块开发与构建系统规范
  guides/                操作指南
  modules/               各模块设计和使用文档
  agents/                agent 工作流说明
  superpowers/           历史设计、方案和计划
build/                   构建产物，不编辑、不提交
CMakeLists.txt           根 CMake 入口，指向 demo/esp32s3_demo
demo.ps1                 ESP-IDF demo 构建/烧录/监视脚本
```

## 快速开始

### ESP32-S3

需要 ESP-IDF 5.x，并设置 `IDF_PATH`。脚本会加载 `$IDF_PATH\export.ps1`。

```powershell
$env:IDF_PATH = "C:\path\to\esp-idf"
.\demo.ps1 -Demo esp32s3_demo -Action build
.\demo.ps1 -Demo esp32s3_demo -Action flash-monitor -Port COM5
```

也可以直接使用 IDF 命令：

```powershell
idf.py -C demo/esp32s3_demo build
```

修改 `DEMO_MODULES`、模块清单或组件依赖后，先重新 configure：

```powershell
idf.py -C demo/esp32s3_demo reconfigure
```

ESP32 demo 的模块清单和接入流程见 [demo/esp32s3_demo/README.md](demo/esp32s3_demo/README.md)。

### STM32F1

工程需要 Keil MDK。脚本默认使用 `E:\Keil_v5`，可用 `-KeilPath` 指定实际安装目录。

```powershell
.\demo\stm32f1_demo\build.ps1 -Action build
.\demo\stm32f1_demo\build.ps1 -Action flash
```

不使用 CMake 清单；源文件、include 路径、HAL 模块和 HAL 源文件都要在 Keil 中显式配置。
详见 [demo/stm32f1_demo/README.md](demo/stm32f1_demo/README.md)。

### 容器环境

`.devcontainer/` 提供 ESP-IDF 镜像配置。它不替代本机工具链；容器内仍需满足 ESP-IDF 的
环境要求。

## 模块目录

“平台 port”列出仓库中已有实现文件的方向，不代表所有 port 都能直接用于 F1 或已经验证。
**以各模块公共头、`port/` 接口头和 `platform/` 下的实现为准。** 当前已有平台的 port `.c`
位于 `platform/mcu/<vendor>/<series>/<模块>/`，模块 `port/` 只保留接口头。

模块不创建任务，也不提供内建任务循环；需要周期推进的模块提供 `process`/`scan`/`update` 等
单步入口，由 demo 或应用按运行环境在主循环或任务中调用。`os_task_create()` 属于 RTOS 侧的
应用组装能力，裸机不提供任务调度。

| 模块（`modules/` 下路径） | 用途 | 平台 port | 备注 |
| --- | --- | --- | --- |
| `drivers/bus/canif` | CAN 接口层：PDU 路由、发送队列/确认、接收分发、bus-off 恢复 | ESP32 | 多实例 `canif_t`；UDS/ISO-TP 链路的 CAN 入口，不要与 `odrive_can` 同时初始化同一个控制器；port 使用 OS mutex/time，TWAI tick 换算仍属平台细节 |
| `drivers/bus/swi2c` | GPIO 模拟 I2C，向上提供 `i2c_transport_t` | STM32 | 位操作细节封装在 port 内 |
| `drivers/bus/uart` | UART 帧解析草图 | 无 | **未完成**，头文件尚未形成可编译接口 |
| `drivers/encoder` | 正交编码器计数、角度、速度 | ESP32 / STM32 | 单实例；参数在 `encoder_config.h` 中配置 |
| `drivers/devices/bq40z80` | BQ40Z80 电量计，SMBus over I2C | ESP32 / STM32 | 集成示例在 `examples/module_examples/bq40z80/`，不属于分层模块本身 |
| `drivers/devices/eeprom` | 24Cxx（I2C）/ 25LCxx（SPI）EEPROM | ESP32 | I2C 使用 `i2c_transport_t`，SPI 使用 `spi_port_driver_t` |
| `drivers/devices/ina226` | INA226 电流/功率监测 | ESP32 / STM32 | 通过 I2C transport 访问 |
| `drivers/devices/inmp441` | INMP441 I2S MEMS 麦克风 | ESP32 | 读取立体声/24bit 原始采样 |
| `drivers/devices/w25q80` | W25Q80 SPI NOR Flash 读写、擦除、状态 | ESP32 / STM32 | 写前需要擦除；SPI host/引脚由 port 宏配置 |
| `protocols/at` | AT 指令事务、响应解析、URC 分发 | ESP32 | 依赖 `uart_port_driver_t` |
| `protocols/fct-protocol` | FCT 工装测试协议（串口上报） | ESP32 | 工位快照、LOG、终值状态；协议见模块内 `protocol.md` |
| `protocols/isotp` | ISO 15765-2 传输层 | 无 port 文件 | 发送函数和毫秒时钟由应用注入；协议状态放在 handle 中 |
| `protocols/mqtt` | MQTT 数据结构草图 | 无 | **未完成**，只有类型定义，没有可用 API；不提供任务入口 |
| `protocols/uds` | ISO 14229 诊断服务与刷写流程 | 无具体实现 | 依赖 ISO-TP；Flash、复位、通信控制等由应用实现 `uds_port.h` |
| `services/log-lib` | 分级日志、时间戳、颜色输出 | ESP32 / STM32 | 驱动表通过 config 注入 |
| `services/sys_manager` | 系统错误位掩码与状态辅助 | 无 | 纯逻辑，无硬件依赖 |
| `services/udisk` | USB Host U 盘 + FatFS 数据记录 | STM32 | 需要 STM32 USB Host/FatFS |
| `components/control/foc` | FOC 数学库、电流环和三相 PWM 下发接口 | ESP32 | port 使用 LEDC；电机参数走模块配置 |
| `components/imu` | ICM-42688-P IMU（SPI） | ESP32 | 内部封装 `icm42688` 子驱动；port 使用 OS mutex/time |
| `components/key` | 多按键扫描、消抖、单击/双击/长按/重复 | ESP32 / STM32 | 单实例、配置表驱动；回调随配置表传入 |
| `components/odrive_can` | ODrive 电机 CAN 协议 | ESP32 | 使用 `framework/include/can_port.h`，自带独立 TWAI port，尚未接入 `canif` |
| `components/ws2812` | WS2812/WS2816 可寻址 RGB 灯带与灯效 | ESP32 / STM32 | ESP32 使用 RMT，port 使用 OS ISR 信号量；STM32 有 GPIO 和 Timer+DMA 两种 port |
| `utils/utility` | 限幅、类型转换、一阶低通等工具函数 | 无 | 纯逻辑 |

以下内容不是模块：

- `platform/mcu/`：现有 ESP32/STM32 平台 port 实现，按平台和模块组织，不属于 `modules/` 模块库。
- `platform/os/`：运行环境适配实现，不属于 `modules/` 模块库。
- `framework/include/`：共享总线接口头、OS 抽象接口和统一错误码，是公共契约，不是模块。
- `examples/port_examples/`：共享总线 `.c` 移植模板，不参与构建。
- `examples/module_examples/bq40z80/`：BQ40Z80 集成示例，依赖应用侧文件，不参与构建。
- `examples/service_table/`：RTOS 信号量/队列接口和 service-table 模式的参考代码，不参与构建。
- `demo/esp32s3_demo/main/ble/`：NimBLE 功能层，包含 GATT、服务、心跳和 BLE 日志。
- `demo/esp32s3_demo/main/web_ota/`：SoftAP + HTTP 网页 OTA 功能层。
- `reference/`：第三方参考源码。
- `modules/protocols/isotp/README.md`：上游 ISO-TP 资料，部分示例仍是旧接口名；当前 API 以
  `include/isotp.h` 为准。

## ESP32 demo 的模块接入方式

ESP32 demo 不使用“每个模块自带 CMakeLists”的方式，而是：

1. 在 `demo/esp32s3_demo/main/CMakeLists.txt` 的 `DEMO_MODULES` 中列出顶层模块的短名；
2. 在 `demo/esp32s3_demo/common/manifests/<模块>.cmake` 中按
   `${DEMO_MODULE_ROOT}/<分类>/<模块>` 列出该模块的 core 源文件、平台 port 源文件、include
   目录和仓库内模块依赖；模块依赖 `framework/include/` 的共享接口头或 OS 接口时，自行把
   `${DEMO_FRAMEWORK_ROOT}/include` 加入 `DEMO_MODULE_INCLUDES`；
3. 由 `common/demo_modules.cmake` 展开为 `DEMO_SRCS` 和 `DEMO_INC_DIRS`；
4. 最后交给 `idf_component_register()` 和 `target_include_directories()`。

ESP32 demo 的运行环境在 `main/CMakeLists.txt` 中由 `DEMO_OS` 选择，并由
`common/demo_os.cmake` 展开为 `DEMO_OS_SRCS`；当前为 `freertos`，实现位于
`platform/os/freertos/`。OS 实现源文件由该脚本单独加上 `framework/include` 路径；demo main
应用层使用 OS 接口时，由 main 组件在 `target_include_directories` 中加入 `framework/include`。

`DEMO_MODULES` 和清单文件名仍使用模块短名，目录分类只体现在清单内的绝对路径中。
只有列进 `DEMO_MODULES`（或其 `DEMO_MODULE_DEPENDS`）的模块才会被编译。ESP-IDF 组件依赖
写在 `PRIV_REQUIRES`，仓库内模块依赖写在模块清单的 `DEMO_MODULE_DEPENDS`，两者不要混用。
BLE 和 Web OTA 是 demo 自己维护的显式源文件列表，不走模块清单。

## 文档与约定

| 文档 | 内容 |
| --- | --- |
| [AGENTS.md](AGENTS.md) | AI 在本仓库工作的入口：当前状态、目录边界、流程、禁止事项和文档维护规则 |
| [CLAUDE.md](CLAUDE.md) | Claude Code 入口，指向通用规则和 Claude Code 侧的 agent 资料 |
| [MODULE_DESIGN.md](MODULE_DESIGN.md) | 模块分层、port 抽象、实例模型、协议组合和设计模式 |
| [CODING_STYLE.md](CODING_STYLE.md) | 命名、文件结构、类型、函数注释、分支注释和格式规范 |
| [platform/README.md](platform/README.md) | Platform 与模块 port 的边界、目录布局和当前实现 |
| [docs/architecture/framework-architecture.md](docs/architecture/framework-architecture.md) | 框架总体架构、模块分类、平台和运行环境边界 |
| [docs/specs/module-development.md](docs/specs/module-development.md) | 模块开发规范（目标设计） |
| [docs/specs/build-system.md](docs/specs/build-system.md) | 目标 CMake 构建系统规范（尚未实现） |
| [docs/guides/README.md](docs/guides/README.md) | 操作指南索引 |
| [docs/modules/README.md](docs/modules/README.md) | 模块文档索引 |
| [demo/esp32s3_demo/README.md](demo/esp32s3_demo/README.md) | ESP32 demo 的模块清单和 CMake 接入教程 |
| [demo/stm32f1_demo/README.md](demo/stm32f1_demo/README.md) | STM32F1 demo 的 Keil 接入教程和 port 现状 |
| `docs/agents/` | issue tracker、triage 标签、领域文档工作流 |

通用原则：所有对话、文档和代码注释使用中文；代码标识符使用英文 `snake_case`（历史 API
保持原样）。新增代码只依赖 C 标准库和仓库已经使用的 ESP-IDF / FreeRTOS / STM32 HAL 头文件，
不引入外部库。

修改代码前先看 [AGENTS.md](AGENTS.md)；涉及架构选择时看 [MODULE_DESIGN.md](MODULE_DESIGN.md)；
涉及命名、注释和格式时看 [CODING_STYLE.md](CODING_STYLE.md)。
