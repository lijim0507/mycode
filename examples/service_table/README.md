# RTOS service-table 参考代码

本目录保存原 `modules/main.c`、`modules/main.h` 的参考代码，包含 `app_main`、信号量/队列统一
操作和任务状态查询等内容，用于参考 service-table 的组织方式。

- 它不是框架模块，不参与任何 demo 或 Keil 工程构建。
- 代码引用的 `IMUBinarySemHandle` 等句柄由旧工程提供，本仓库没有对应定义，不能单独编译。
- 新模块不应依赖这里的类型；模块公共 API 与实例模型以各模块公共头为准。
