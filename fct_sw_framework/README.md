# FCT 工装软件框架

本目录是 RDH 09-FT 系列 FCT 工装的软件框架，不在任何单个工程仓库内维护。

- `FCT工装软件框架.md`：框架规范（目录、单元职责、接口、行为、命名、接入清单）。
- `skeleton/`：可编译的最小工程骨架，新工装整目录复制后按规范第 6 节替换即可。

骨架的公共单元（`rtos/`、`fct/`、`test/drv_key`、`drv_line_sig`、`drv_led`）是与
09-FT-03 / 09-FT-04 同一份实现；`board.h` 的引脚和 `app_test.c` 的测试项是带 `TODO`
的占位。改框架时本目录和两个参考工程一起改。

骨架首次编译时还没有 `build/` 元数据，如果本机没装 ESP-IDF 的 PowerShell profile，
先在当前会话里执行 `esp-idf\export.ps1`（或设好 `IDF_PATH` / `IDF_TOOLS_PATH` /
`IDF_PYTHON_ENV_PATH`），再跑 `software/.agents/skills/esp-idf-build/scripts/build.cmd`。
