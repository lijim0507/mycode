# BQ40Z80 集成示例

本目录保存原 `modules/bq40z80/bms.c`、`bms.h` 的集成示例，用于参考 BQ40Z80 在应用层的初始化和
周期读取方式。它不是 BQ40Z80 模块的分层源码，也不是模块公共 API。

- 示例依赖应用侧的 `app_bms.h`、`app_bq40z80.h`、`app_rtos.h`，这些文件不在本仓库中。
- 示例不会被任何 demo 的 CMake 清单或 Keil 工程编译；使用时需要结合具体工程补齐依赖。
- 模块本身的公共 API 以 `modules/drivers/devices/bq40z80/include/bq40z80.h` 为准。
