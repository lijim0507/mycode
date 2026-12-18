# platform — MCU 与运行环境适配

本目录集中存放可从模块中复用的平台适配实现，把 `modules/` 中的模块与具体 MCU 厂商库、启动文件、
运行时环境隔离。目录按两个维度组织：`mcu/` 存放 MCU 平台 port 实现，`os/` 存放运行环境适配；
模块的 port 接口归模块所有。

## 当前状态

现有模块的 port `.c` 已迁入 `mcu/`，模块的 `port/` 只保留接口头和 getter 声明。

| 平台目录 | 已有模块实现 |
| --- | --- |
| `mcu/esp32/esp32s3/` | `at`、`bq40z80`、`canif`、`eeprom`、`encoder`、`fct-protocol`、`foc`、`imu`、`ina226`、`inmp441`、`key`、`log-lib`、`odrive_can`、`w25q80`、`ws2812` |
| `mcu/stm32/stm32f1/` | `log-lib`、`w25q80` |
| `mcu/stm32/stm32f4/` | `bq40z80`、`encoder`、`ina226`、`key`、`swi2c` |
| `mcu/stm32/stm32h7/` | `ws2812`（`stm32_gpio.c`、`stm32_timer+dma.c`） |
| `mcu/stm32/common/` | `udisk`（依赖工程的 USB Host/FatFS 中间件） |

OS 适配已提供两套实现：

- `os/freertos/`：`os_task`、`os_mutex`、`os_sem`、`os_time`、`os_critical`、`os_common`
  的 FreeRTOS 实现，已接入 ESP32 demo。要求 `configUSE_MUTEXES = 1`、
  `configUSE_COUNTING_SEMAPHORES = 1`、`configSUPPORT_DYNAMIC_ALLOCATION = 1`，互斥锁和
  信号量通过 create/delete 管理内核对象。ESP-IDF 构建时，ISR 入口放在 IRAM。
- `os/baremetal/`：`os_task`、`os_mutex`、`os_sem`、`os_time`、`os_critical`、`os_common`
  的裸机实现，已接入 STM32F1 demo。mutex 在没有任务并发的场景下退化为状态检查；信号量
  使用静态池（默认 8 个，可由 `OS_BAREMETAL_SEM_POOL_SIZE` 覆盖）；时间与临界区通过
  `os_baremetal_port_*` 平台后端提供。裸机没有任务调度，`os_task_create()` 和
  `os_task_delete_current()` 返回 `EF_ERR_NOT_SUPPORT`。当前 STM32F1 后端位于
  `platform/mcu/stm32/stm32f1/os/os_baremetal_port.c`，使用 `HAL_GetTick()` 和 PRIMASK。

OS 接口的 ISR 语义：`os_sem_give_from_isr()` 只通过输出参数报告是否唤醒了更高优先级任务，
不在内部切换；调用方应在 ISR 退出时调用 `os_yield_from_isr()`，或在平台 ISR 回调中把该标志
返回给驱动。ESP32 的 `canif`（锁、时间）、`imu`（锁、延时）、`ws2812`（ISR 信号量）port
已迁移到 OS 接口；`canif` 的 TWAI tick 超时换算仍属于平台驱动细节。

ESP32 demo 的应用层任务创建、任务延时和 BLE 日志互斥锁也使用 `os_task`、`os_time`、
`os_mutex` 接口；BLE、WiFi、OTA、NVS 等 ESP-IDF 专属功能仍直接调用 ESP-IDF。

说明：

- 现有实现沿用文件名中的平台前缀（如 `esp32_canif_port.c`、`stm32_w25q80_port.c`）；平台目录
  已经表达目标平台，本次迁移不额外重命名文件，避免引入与目录调整无关的引用变化。
- 当前 STM32F1 demo 只接入了 `utility`，表里的 STM32F1 模块 port 实现尚未加入 Keil 工程；
  OS baremetal 适配源文件已经加入 Keil 工程。
- STM32F4 和 STM32H7 的现有 port 仅作为迁移后的实现保留，未接入当前 demo；移植前先确认 HAL 系列。
- `platform/mcu/stm32/stm32f1/canif/` 等目录目前不存在对应实现；`canif` 当前只有 ESP32 实现。
- 厂商 HAL、CMSIS、SDK 尚未复制到 `platform/vendor/`，仍由各 demo 工程自带；OS 接口在
  `framework/include/os/` 定义，FreeRTOS 和 baremetal 实现均已接入对应当前 demo。

## 边界

| 内容 | 归属 |
| --- | --- |
| 模块的 port 接口与 getter 声明 | `modules/<分类>/<模块>/port/` |
| 模块某平台 port 的实现 | `platform/mcu/<vendor>/<series>/<模块>/` |
| 厂商 HAL、CMSIS、SDK | `platform/vendor/`（规划） |
| 裸机、FreeRTOS、ESP-IDF 等运行环境适配 | `platform/os/<runtime>/` |
| 裸机 OS 的时基、临界区等 MCU 后端 | `platform/mcu/<vendor>/<series>/os/` |
| 产品/板级初始化、启动文件和链接脚本 | `demo/` 或后续 `projects/` |
| CubeMX、ESP-IDF 工程配置 | `demo/` 或后续 `projects/` |
| 模块的通用实现与协议逻辑 | `modules/<分类>/<模块>/core/` |

## 约束

1. 模块 core 不得直接包含厂商 SDK 或 RTOS 原生头文件；平台差异通过模块 port 接口进入。
2. 新增平台实现直接放到本目录的 `mcu/<vendor>/<series>/<模块>/` 下，不要再放回
   `modules/.../port/`。
3. 模块的 port 头只声明接口、getter 和约定，不包含平台 SDK 头文件，也不实现硬件初始化。
4. 平台实现只依赖模块 port 头、HAL/OS 接口和必要的厂商 SDK；不要把 demo 的完整 CubeMX /
   ESP-IDF 工程整体搬进本目录。
5. 迁移或新增实现后同步更新模块清单、demo 的 Keil/CMake 接入路径和本文件。
