# mycode — 嵌入式驱动模块库

本仓库用于积累可复用的嵌入式驱动模块，主要面向 ESP-IDF / ESP32（FreeRTOS），部分模块带有
STM32 port。模块按“可复制到实际工程”的方式组织；仓库同时提供 ESP32-S3 和 STM32F1 两个
demo，用来演示模块接入、外设配置和典型使用方式。

**模块库不是固件工程。** 不要期望一次编译整个 `modules/`；实际参与编译的是 demo 在
`DEMO_MODULES` 中选中的模块。当前没有自动化测试，验证主要依赖 demo 构建和上板检查。

## 当前状态

- `modules/` 是可复用驱动库，模块完成度不同；`mqtt`、`uart` 仍是未完成代码。
- `demo/esp32s3_demo/` 是 ESP-IDF 5.x 工程，可构建、烧录和监视。
- `demo/stm32f1_demo/` 是 Keil MDK + STM32F1 HAL 裸机工程；当前只接入了 `utility`。
  部分 STM32 port 面向 F4/H7 HAL，不能直接用于 F1，移植前先确认 port 文件里的 HAL 系列。
- BLE 和 Web OTA 是 **ESP32 demo 内的功能层**（`main/ble/`、`main/web_ota/`），不是
  `modules/` 下的模块。仓库中不存在 `modules/ble/`、`modules/ble_log/`。
- `reference/` 是第三方参考实现，不是本项目代码，默认只读。
- `docs/superpowers/` 保存历史设计与计划，可能与当前实现不一致，不作为现行规范。

## 目录

```text
modules/                 可复用驱动模块（每个模块通常含 include/ core/ port/）
  can_diag/              诊断协议栈容器：isotp/ 与 uds/
  port demo/             共享总线接口类型与移植模板（使用时只取头文件，.c 不参与构建）
demo/
  esp32s3_demo/          ESP-IDF 示例；CMake 清单式接入 modules
  stm32f1_demo/          Keil MDK 示例；手动接入 modules
reference/               第三方参考实现（MultiButton、lwbtn 等）
docs/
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
**以各模块公共头和 `port/` 文件为准。**

| 模块 | 用途 | 平台 port | 备注 |
| --- | --- | --- | --- |
| `at` | AT 指令事务、响应解析、URC 分发 | ESP32 | 依赖 `uart_port_driver_t` |
| `bq40z80` | BQ40Z80 电量计，SMBus over I2C | ESP32 / STM32 | 模块根目录的 `bms.c/.h` 是集成示例，不属于分层模块本身 |
| `canif` | CAN 接口层：PDU 路由、发送队列/确认、接收分发、bus-off 恢复 | ESP32 | 多实例 `canif_t`；UDS/ISO-TP 链路的 CAN 入口，不要与 `odrive_can` 同时初始化同一个控制器 |
| `can_diag/isotp` | ISO 15765-2 传输层 | 无 port 文件 | 发送函数和毫秒时钟由应用注入；协议状态放在 handle 中 |
| `can_diag/uds` | ISO 14229 诊断服务与刷写流程 | 无具体实现 | 依赖 ISO-TP；Flash、复位、通信控制等由应用实现 `uds_port.h` |
| `eeprom` | 24Cxx（I2C）/ 25LCxx（SPI）EEPROM | ESP32 | I2C 使用 `i2c_transport_t`，SPI 使用 `spi_port_driver_t` |
| `encoder` | 正交编码器计数、角度、速度 | ESP32 / STM32 | 单实例；参数在 `encoder_config.h` 中配置 |
| `fault_log` | 故障记录、冻结帧、事件与开机历史持久化 | ESP32 | ESP32 port 使用 NVS |
| `fct-protocol` | FCT 工装测试协议（串口上报） | ESP32 | 工位快照、LOG、终值状态；协议见模块内 `protocol.md` |
| `foc` | FOC 数学库、电流环和三相 PWM 下发接口 | ESP32 | port 使用 LEDC；电机参数走模块配置 |
| `imu` | ICM-42688-P IMU（SPI） | ESP32 | 内部封装 `icm42688` 子驱动 |
| `ina226` | INA226 电流/功率监测 | ESP32 / STM32 | 通过 I2C transport 访问 |
| `inmp441` | INMP441 I2S MEMS 麦克风 | ESP32 | 读取立体声/24bit 原始采样 |
| `key` | 多按键扫描、消抖、单击/双击/长按/重复 | ESP32 / STM32 | 单实例、配置表驱动；回调随配置表传入 |
| `log-lib` | 分级日志、时间戳、颜色输出 | ESP32 / STM32 | 驱动表通过 config 注入 |
| `mqtt` | MQTT 数据结构草图 | 无 | **未完成**，只有类型定义和一个空的 `mqtt_task()` 占位，没有可用 API |
| `odrive_can` | ODrive 电机 CAN 协议 | ESP32 | 使用共享的 `can_port_driver_t`，自带独立 TWAI port，尚未接入 `canif` |
| `port demo` | 共享 SPI/I2C/UART/CAN 接口类型和移植模板 | 无实现 | 使用时只取头文件；`.c` 是空桩，不参与构建；目录名含空格 |
| `swi2c` | GPIO 模拟 I2C，向上提供 `i2c_transport_t` | STM32 | 位操作细节封装在 port 内 |
| `sys_manager` | 系统错误位掩码与状态辅助 | 无 | 纯逻辑，无硬件依赖 |
| `uart` | UART 帧解析草图 | 无 | **未完成**，头文件尚未形成可编译接口 |
| `udisk` | USB Host U 盘 + FatFS 数据记录 | STM32 | 需要 STM32 USB Host/FatFS |
| `utility` | 限幅、类型转换、一阶低通等工具函数 | 无 | 纯逻辑 |
| `w25q80` | W25Q80 SPI NOR Flash 读写、擦除、状态 | ESP32 / STM32 | 写前需要擦除；SPI host/引脚由 port 宏配置 |
| `ws2812` | WS2812/WS2816 可寻址 RGB 灯带与灯效 | ESP32 / STM32 | ESP32 使用 RMT；STM32 有 GPIO 和 Timer+DMA 两种 port |

以下内容不是模块：

- `modules/main.c`、`modules/main.h`：RTOS 信号量/队列接口和 service-table 模式的参考代码，
  不参与构建。
- `demo/esp32s3_demo/main/ble/`：NimBLE 功能层，包含 GATT、服务、心跳和 BLE 日志。
- `demo/esp32s3_demo/main/web_ota/`：SoftAP + HTTP 网页 OTA 功能层。
- `reference/`：第三方参考源码。
- `modules/can_diag/isotp/README.md`：上游 ISO-TP 资料，部分示例仍是旧接口名；当前 API 以
  `include/isotp.h` 为准。

## ESP32 demo 的模块接入方式

ESP32 demo 不使用“每个模块自带 CMakeLists”的方式，而是：

1. 在 `demo/esp32s3_demo/main/CMakeLists.txt` 的 `DEMO_MODULES` 中列出顶层模块；
2. 在 `demo/esp32s3_demo/common/manifests/<模块>.cmake` 中列出该模块的 core 源文件、平台
   port 源文件、include 目录和仓库内模块依赖；
3. 由 `common/demo_modules.cmake` 展开为 `DEMO_SRCS` 和 `DEMO_INC_DIRS`；
4. 最后交给 `idf_component_register()` 和 `target_include_directories()`。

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
| [demo/esp32s3_demo/README.md](demo/esp32s3_demo/README.md) | ESP32 demo 的模块清单和 CMake 接入教程 |
| [demo/stm32f1_demo/README.md](demo/stm32f1_demo/README.md) | STM32F1 demo 的 Keil 接入教程和 port 现状 |
| `docs/agents/` | issue tracker、triage 标签、领域文档工作流 |

通用原则：所有对话、文档和代码注释使用中文；代码标识符使用英文 `snake_case`（历史 API
保持原样）。新增代码只依赖 C 标准库和仓库已经使用的 ESP-IDF / FreeRTOS / STM32 HAL 头文件，
不引入外部库。

修改代码前先看 [AGENTS.md](AGENTS.md)；涉及架构选择时看 [MODULE_DESIGN.md](MODULE_DESIGN.md)；
涉及命名、注释和格式时看 [CODING_STYLE.md](CODING_STYLE.md)。
