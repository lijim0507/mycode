# AGENTS.md

给 AI 编程助手用的项目指南。本工程由 `D:\Project\fct_sw_framework\skeleton\` 复制而来，
框架约定见 `D:\Project\fct_sw_framework\FCT工装软件框架.md`（V1.1）。改代码前先读本文件。

## 项目概况

- 工装板：ESP32-S3，ESP-IDF v5.5.3，FreeRTOS，`CONFIG_FREERTOS_HZ=1000`。
- 语言：C，`.clang-format` 为 Allman、4 空格、行宽 132。

## 复制骨架后的接入顺序

1. 改 `software/CMakeLists.txt` 的 `project()` 和 `PROJECT_VER`。
2. 改 `main/common/board.h`：把所有 `TODO` 引脚换成本工装接线说明的引脚，删掉用不到的单元。
3. 改 `main/common/app_version.h` 的 `APP_PROJECT_NAME`。
4. 改 `main/fct/app_fct.h` 的 `APP_FCT_TOOL_NUM`（按工装铭牌）。
5. 改 `main/test/app_test.c` 的 `g_stages[]`：按顺序填本工装的测试阶段（每项一次完整测试、
   阻塞执行、返回 `bool`，同时填 `name` 和默认 `ng_code`）；判定规则和灯态写在阶段和结果态里；
   没有的按键从 `drv_key_id_t` 删掉。
6. 需要新硬件就加 `main/test/drv_<dut>.c/.h`，引脚加到 `board.h`。
7. 更新 `main/CMakeLists.txt` 的 SRCS 和本文件的目录说明。

## 目录

业务源码放 `main/`：

- `common/`：`board.h` 板级引脚与电气常量，`app_version.h` 工程名。
- `rtos/`：任务、互斥锁，集中创建。
- `fct/`：上位机 #FCT 行协议上报，单工位。
- `test/`：本工装测试流程与工装侧单元：`app_test`（阶段表）、`drv_key`、
  `drv_line_sig`、`drv_led`，以及本工装专属驱动 `drv_<dut>`。

## 测试流程（`test/app_test`）

- 只有 `IDLE` / `TEST` 两个**模式**，模式表 + `app_test_transition()` 是唯一切换点。
- `TEST` 内是**测试阶段序列** `g_stages[]`；`g_step` 是阶段下标，
  `== APP_TEST_STAGE_COUNT` 表示阶段已跑完或已失败（结果态）。
- 阶段**阻塞执行**、返回 `bool`；阶段函数里不碰 `g_step`、不切模式、不写产线两线。
- `app_test_advance()` 是唯一推进点：`false` 记本轮 NG 并直接跳到 `COUNT`（失败即止）。
- 结果态不是阶段：灯态由工装决定，等操作键后才 `run_exit` 输出结果。
- 中止：阶段里调 `app_test_request_abort()` 再 `return false`，本轮当拍结束，码 4。
- 失败码：默认取阶段表的 `ng_code`，需要时阶段调 `app_test_set_ng_code()` 覆盖。
- 按键：`IDLE` 和结果态由 `app_test_poll()` 每拍采样；**阻塞阶段在自己循环里按 10 ms 采样**，
  不能两处同时调 `drv_key_poll()`。

## RTOS

所有 FreeRTOS 对象在 `main/rtos/app_rtos.c` 创建。业务模块只暴露任务入口，经 `app_rtos.h`
使用队列和信号量。任务循环每拍只调 `app_test_poll()` 后延时。

## 模块分层

- `app_<module>.c/.h`：业务、状态机、跨模块 API。
- `drv_<module>.c/.h`：硬件与分区细节。

跨模块只包含 `app_<module>.h`；`drv_*.h` 只留给同模块的 `app_*.c` / `drv_*.c`。
`common/board.h` 是唯一例外，任何模块都可以包含。

## 命名和代码风格

遵循《XENO 嵌入式软件编程规范 v1.1》。

- 禁止拼音命名；禁止单字母变量，循环里的 `i`/`j`/`k` 除外。
- 文件名 `snake_case.c` / `snake_case.h`。
- 应用层 `app_<module>_<action>()`，驱动层 `drv_<module>_<action>()`，
  阶段函数 `app_test_stage_<name>()`。
- 局部变量 `snake_case`，指针建议 `p_` 前缀。
- 文件内私有全局 `static`，`g_` 前缀。
- 宏和枚举值 `ALL_CAPS_WITH_UNDERSCORES`；类型 `snake_case_t`。
- 头文件保护 `#ifndef __APP_MODULE_H`；C++ 兼容用 `extern "C"`。
- 系统头文件在前，项目头文件在后；无参函数写 `void`。
- 公共接口写 Doxygen：用途、参数、返回值、单位、调用上下文；阶段函数要写清阻塞多久、
  是否响应按键。
- 注释用中文；改代码同步改注释；不用的代码删掉。

## 验证

改完固件后必须编译。在 `software/` 下跑：

```text
.agents/skills/esp-idf-build/scripts/build.cmd
```

不要在 PATH 里找 `idf.py`。

## 改代码检查清单

1. 阶段函数有没有改 `g_step`、切模式、写产线两线。
2. 失败码是不是阶段表默认码，或 `app_test_set_ng_code()` 覆盖后的码。
3. 阻塞阶段有没有在循环里按 10 ms 采样按键、并按块 `vTaskDelay` 让出 CPU。
4. 有没有跨模块包含 `drv_*.h`。
5. RTOS 对象是不是都在 `app_rtos.c/.h`。
6. 有没有更新 `main/CMakeLists.txt`。
7. 产线两线是不是只在结束本轮时写。
8. 用上面的 `build.cmd` 编译过。
