# platform — MCU 与运行环境适配

本目录用于集中存放可在多个工程复用的平台适配代码，把 `modules/` 中的模块与具体 MCU 厂商库、
启动文件、运行时环境隔离。模块的 port 接口归模块所有，具体平台实现逐步迁移到这里。

## 当前状态

本目录目前只建立边界说明，尚未迁移任何 port 实现。现有 ESP32 / STM32 port 文件仍位于各模块的
`port/` 目录；demo 中的 CubeMX / ESP-IDF 工程配置、启动文件、链接脚本和板级初始化继续保留在
`demo/`。

## 边界

| 内容 | 归属 |
| --- | --- |
| 模块的 port 接口与 getter 声明 | `modules/<分类>/<模块>/port/` |
| 模块某平台 port 的实现 | `platform/<vendor>/<series>/<模块>/` |
| 厂商 HAL、CMSIS、SDK | `platform/vendor/` |
| 裸机、FreeRTOS、ESP-IDF 等运行环境适配 | `platform/os/<runtime>/` |
| 产品/板级初始化、启动文件和链接脚本 | `demo/` 或后续 `projects/` |
| CubeMX、ESP-IDF 工程配置 | `demo/` 或后续 `projects/` |
| 模块的通用实现与协议逻辑 | `modules/<分类>/<模块>/core/` |

## 迁移原则

1. 先确认现有 demo 可以构建，再逐步把已确认可复用的平台代码迁移出来。
2. 模块 core 不得直接包含厂商 SDK 或 RTOS 原生头文件；平台差异通过模块 port 接口进入。
3. 不要把 demo 的完整 CubeMX / ESP-IDF 工程整体搬进 `platform/`；板级初始化和工程配置仍归项目。
4. 一次只迁移一个平台、一个模块的 port 实现，并同步更新对应模块清单和 demo 接入路径。
5. 迁移完成后，模块目录只保留 port 接口，不再同时保留该平台的实现文件。
