# FCT 工装软件框架

| 项目 | 内容 |
| --- | --- |
| 正本位置 | `D:\Project\fct_sw_framework\FCT工装软件框架.md` |
| 版本 | V1.0 |
| 日期 | 2026-12-11 |
| 适用 | RDH 09-FT 系列 FCT 工装（ESP32-S3 / ESP-IDF v5.5.3 / FreeRTOS） |
| 已落地 | 09-FT-03 霍尔板、09-FT-04 L 型背部灯板 |
| 待迁移 | 09-FT-05 点阵屏灯板、09-FT-06 主板、09-FT-07 驱动板 |

本文件是各 FCT 工装软件工程的共同约定。工程代码与本文件冲突时，以本文件为准，改代码；
硬件引脚以各工装的《硬件接线说明》为准。命名、注释的通用规则仍遵循《XENO 嵌入式软件编程规范 v1.1》
和各工程 `software/AGENTS.md`，本文件只补充框架层面必须一致的部分。

---

## 1. 目录骨架

每台工装的源码都放在 `software/main/`，一级目录固定为 `common/`、`rtos/`、`fct/`、`test/`
（外加本工装需要的专属模块目录，如 `can/`、`screen/`）。

```text
software/
├─ CMakeLists.txt              工程入口，PROJECT_VER 在这里
├─ sdkconfig.defaults          统一：esp32s3 / FREERTOS_HZ=1000 / 8MB Flash / 日志走 USB-Serial-JTAG
├─ .clang-format               Allman、4 空格、行宽 132
├─ AGENTS.md                   工程指南，目录说明与本文对应
└─ main/
   ├─ main.c                   只打印启动信息，然后调用 app_rtos_start()
   ├─ CMakeLists.txt           INCLUDE_DIRS 只写 "."，SRCS 按目录列全
   ├─ common/                  板级信息：引脚、工程名
   │  ├─ board.h
   │  └─ app_version.h
   ├─ rtos/                    任务、优先级、栈、锁集中创建
   │  ├─ app_rtos.c
   │  └─ app_rtos.h
   ├─ fct/                     上位机 #FCT 行协议上报（单工位）
   │  ├─ app_fct.c  app_fct.h
   │  └─ drv_fct.c  drv_fct.h
   └─ test/                    本工装的测试流程与工装侧硬件
      ├─ app_test.c  app_test.h
      ├─ drv_key.c   drv_key.h
      ├─ drv_line_sig.c drv_line_sig.h
      ├─ drv_led.c   drv_led.h
      └─ drv_<dut>.c drv_<dut>.h     本工装专属（如 drv_hall），没有就不建
```

`test/` 里固定有 `app_test`、`drv_key`、`drv_line_sig`、`drv_led` 四个框架单元，
其余文件都是本工装专属的检测驱动，命名 `drv_<被测对象或器件>`。

## 2. 分层与包含规则

- 依赖方向：`main` → `rtos` / `test` / `fct`；`test` 内 `app_test` → `drv_*`；`drv_*` 不反向调 `app_test`。
- 跨模块只包含 `app_<module>.h`；`drv_*.h` 只给同模块的 `app_*.c` / `drv_*.c` 用。
- **唯一例外**：`common/board.h` 是引脚和板级常量的公共头，任何模块都可以包含。
- include 写法：同模块内直接 `#include "drv_key.h"`；跨模块带目录前缀 `#include "test/app_test.h"`。
- `main/CMakeLists.txt` 只写 `INCLUDE_DIRS "."`，不把各子目录加到搜索路径。
- 新增任务或队列必须改 `app_rtos.c/.h`，业务模块不自己建任务。

## 3. 单元职责与接口

### 3.1 `test/app_test`：本工装的测试流程

```c
typedef struct
{
    void (*enter)(void);  /* 进入模式时执行一次 */
    void (*main)(void);   /* 模式运行中每拍执行一次 */
    void (*exit)(void);   /* 离开模式时执行一次 */
} app_test_mode_t;

void app_test_task(void *p_arg);  /* 任务入口，供 app_rtos 创建 */
void app_test_poll(void);         /* 推进一拍 */
```

约定：

- 只有 `IDLE`、`TEST` 两个模式；模式表 + `app_test_transition()` 是**唯一**的切换决策点，
  模式函数里不出现切换动作。
- 初始化流程末尾补一次 `g_modes[g_mode].enter()`；之后每次进入都由切换流程负责。
- 任务里每拍顺序固定：`drv_key_poll()` → 本工装传感器/序列 → `app_test_poll()` → `vTaskDelay(一拍)`。
- 一拍周期由 `app_test.c` 自己的宏定义（如 `APP_TEST_TICK_MS 10`），不从 `board.h` 取。
- 测试项（霍尔、灯序列、CAN 交互等）是本工装内容，不在框架约束范围内。

### 3.2 `test/drv_key`：工装上的全部按键

```c
typedef enum
{
    DRV_KEY_ID_OP = 0,   /* 起停键，每台工装都有 */
    DRV_KEY_ID_OK,       /* 目检判定 OK，没有就删掉这一项 */
    DRV_KEY_ID_NG,       /* 目检判定 NG，没有就删掉这一项 */
    DRV_KEY_ID_COUNT,
} drv_key_id_t;

int32_t drv_key_init(void);
void drv_key_poll(void);
bool drv_key_rising(drv_key_id_t key);   /* 本拍是否产生按下边沿 */
```

约定：

- 一个单元管本工装**全部**按键，按 `drv_key_id_t` 访问，不另开 `drv_button` / `drv_verdict_key`。
- 枚举按本工装实际存在的键定义，没有的键不写，避免"永远返回 false"的假接口。
- 对外只提供**按下边沿**，不提供电平轮询；消抖后的稳定状态留在单元内部。
- 消抖参数是本单元的私有宏：30 ms 确认、10 ms 采样周期（`DRV_KEY_DEBOUNCE_MS` /
  `DRV_KEY_SAMPLE_PERIOD_MS`），调用方必须按 10 ms 周期调 `drv_key_poll()`。
- 引脚宏在 `common/board.h`：`DRV_KEY_<键>_GPIO`、`DRV_KEY_<键>_ACTIVE_LEVEL`。

### 3.3 `test/drv_line_sig`：产线结果输出（唯一出口）

```c
int32_t drv_line_sig_init(void);
void drv_line_sig_set_result(bool pass);
void drv_line_sig_set_idle(void);
```

约定：

- 双线编码固定：空闲 `H,H`；OK `L,H`；NG `H,L`。`L,L` 永不出现。
- `drv_line_sig_set_result()` / `drv_line_sig_set_idle()` 返回 `void`，GPIO 写失败不向业务层传播。
- 只有 `app_test` 调它；开轮（`run_enter`）时 `set_idle()` 撤销上一轮结论，结束本轮时
  `set_result()` 定格结论，结论保持到下一轮开轮。
- 上电到 `gpio_config` 之间引脚悬空，依赖产线侧上拉保证读到 `H,H`，`board.h` 注释里写明这一点。
- 引脚宏在 `common/board.h`：`DRV_LINE_SIG_OK_GPIO`、`DRV_LINE_SIG_NG_GPIO`、
  `DRV_LINE_SIG_IDLE_LEVEL`。

### 3.4 `test/drv_led`：给操作员看的指示灯

框架只约定两件事：`drv_led_init()` 上电后灯全灭；`drv_led_clear()` 一次熄灭全部。
点亮接口随灯的类型各自实现，不强行统一：

- 离散 LED：`drv_led_set(uint32_t channel, bool on)`
- WS2812 灯带：`drv_led_set_pixel(uint32_t index, uint8_t r, uint8_t g, uint8_t b)` + `drv_led_refresh()`

灯态（什么时候亮什么）由 `app_test` 决定，驱动不保存业务状态。

### 3.5 `fct/`：上位机上报

```c
int32_t app_fct_init(void);
void    app_fct_poll(void);
void    app_fct_task(void *p_arg);
int32_t app_fct_start(void);
int32_t app_fct_end(void);
int32_t app_fct_result_ok(void);
int32_t app_fct_result_ng(uint16_t err_code);
int32_t app_fct_log(app_fct_log_level_t level, const char *p_text);
int32_t app_fct_logf(app_fct_log_level_t level, const char *p_fmt, ...);
int32_t app_fct_set_sn(const char *sn);
int32_t app_fct_set_ext(const char *key, const char *value);
int32_t app_fct_clear_ext(void);
```

约定：

- **单工位实现**：状态是单个 `g_station`，接口不带工位号，上报帧 `station` 固定 1。
  以后真需要多工位时另立需求，不在本框架里预留数组和工位参数。
- 上报是旁路：`app_fct_init()` 失败只打警告，测试流程和产线两线照常工作
  （`g_fct_ready` 标志控制）。
- 时序固定：开轮前 `app_fct_start()`；过程 `app_fct_log*()` 只在 `TESTING` 且未判定期间有效；
  结束前先 `result_ok()` / `result_ng()` 再 `app_fct_end()`；未判定就结束则直接 `end()`。
- 状态和组帧缓冲由测试任务与上报任务共享，所有接口内部持有 `app_rtos_fct_lock()`。
- 工装编号在 `app_fct.h` 的 `APP_FCT_TOOL_NUM`，每台工装一个，出厂前按铭牌改。
- `set_sn` / `set_ext` / `clear_ext` 当前无调用方，保留给以后接扫码枪的工装，不要删。

### 3.6 `common/board.h`：板级头

- 只放：**全部**引脚宏、有效电平/空闲电平这类电气常量。
- 不放：采样周期、消抖时间、序列时长、缓冲区大小等运行参数，这些归各自 `.c`。
- 引脚宏命名：`DRV_<单元>_<用途>_GPIO` / `DRV_<单元>_<用途>_ACTIVE_LEVEL`，例如
  `DRV_KEY_OP_GPIO`、`DRV_KEY_OK_GPIO`、`DRV_LINE_SIG_OK_GPIO`、`DRV_LED1_GPIO`、
  `DRV_HALL1_GPIO`、`DRV_FCT_UART_TX_GPIO`。
- 文件头用一段注释写清引脚来源（TST 底板连接器 / 硬件改版日期）和已被占用的脚（USB、RS485 等）。

### 3.7 `common/app_version.h`：工程名

```c
#define APP_PROJECT_NAME "rd-09-ft-03"
```

只放工程名，版本号仍在根 `CMakeLists.txt` 的 `PROJECT_VER`。

### 3.8 `rtos/`：任务与锁

- 所有任务在 `app_rtos_start()` 里创建；栈大小、优先级用 `RTOS_*` 宏，不写裸数字。
- 对外只暴露 `app_rtos_start()`、`app_rtos_fct_lock()`、`app_rtos_fct_unlock()`。
- 不做周期心跳日志；调试打印用完即删。

## 4. 行为约定（跨工装一致）

1. 上电：初始化外设 → 两线 `H,H` → `IDLE`，灯全灭。
2. 开轮：`IDLE` 下操作键按下边沿 → （上报侧允许时）`app_fct_start()` → `TEST`；
   `run_enter` 里两线回 `H,H`、清上一轮锁存、启动测试项。
3. 测试中：判定键（或自动判定）只锁存结论，**不**写产线两线；写两线只发生在结束本轮时。
4. 结束：`TEST` 下操作键按下边沿 → `run_exit` 写 `set_result(pass)` → 上报终值 `result_ok/ng`
   → `app_fct_end()` → 回 `IDLE`，结论保持在两线上。
5. 未判定就结束：两线保持 `H,H`，上报只发 `end()`（中止不算 NG），`LOG` 警告一条。
6. 按键、指示、两线输出的路径上不得出现下载、擦写、长等待；长耗时动作必须让出任务。

## 5. 命名、注释与文件约定

- 单元按**职责**命名：`key`（按键）、`line_sig`（产线信号）、`led`（指示）、`hall`（被测对象），
  不按器件型号命名，也不允许同一职责两种叫法（`button`/`key`、`indicator`/`ws2812`、`proio`）。
- 函数：`drv_<unit>_<action>()`、`app_test_<action>()`；类型 `snake_case_t`；宏大写。
- 文件内私有全局 `g_` 前缀，日志标签 `g_tag`。
- 每个对外 `.c` 配同名 `.h`；头文件有 `#ifndef __XXX_H` 保护和 `extern "C"`。
- 对外接口写 Doxygen：用途、参数、返回值、单位、调用上下文。
- 注释用中文；改代码同步改注释；不用的代码删掉。
- 源文件 UTF-8（无 BOM），缩进 4 空格，走 `.clang-format`。

## 6. 新工装接入清单

1. 复制 `skeleton/` 成新工程，改根 `CMakeLists.txt` 的 `project()` 和 `PROJECT_VER`。
2. 改 `common/board.h`：引脚、有效电平；删掉本工装没有的单元。
3. 改 `common/app_version.h` 的 `APP_PROJECT_NAME`。
4. 改 `fct/app_fct.h` 的 `APP_FCT_TOOL_NUM`（按工装铭牌）。
5. 写 `test/app_test.c`：测试项、判定规则、灯态；没有的键从 `drv_key_id_t` 删掉。
6. 需要新硬件就加 `test/drv_<dut>.c/.h`，引脚加到 `board.h`。
7. 更新 `main/CMakeLists.txt` 的 SRCS，`INCLUDE_DIRS` 保持 `"."`。
8. 更新 `AGENTS.md` 的目录说明。
9. 在 `software/` 下用 `.agents/skills/esp-idf-build/scripts/build.cmd` 编译通过。

`skeleton/` 是一个能直接编译的最小工程：`rtos/`、`fct/`、`drv_key`、`drv_line_sig`、
`drv_led` 都是真实现，`board.h` 的引脚和 `app_test.c` 的测试项带 `TODO`，复制后按上面
第 1~9 步替换即可。

## 7. 迁移状态

| 工装 | 状态 | 说明 |
| --- | --- | --- |
| 09-FT-03 | 已按本框架落地 | `test/` 四单元 + `drv_hall`；只有起停键 |
| 09-FT-04 | 已按本框架落地 | `test/` 四单元；起停键 + OK/NG 判定键 |
| 09-FT-05 | 已按本框架落地 | `test/` 四单元 + `can`/`dut_if`/`swd`/`flasher`/`image`/`chip`；`fct/` 已接（工装号 `09_FT_05_0001`）；起停键 + OK/NG 判定键；烧录是 TEST 的 `FLASH` 子步骤，会话同步阻塞 |
| 09-FT-06 | 待迁移 | `test/drv_test`、产线在 `line/`（有 `app_line`）、无 `common/` |
| 09-FT-07 | 待迁移 | 同 05 形状 |

迁移时优先做"文件搬家 + 改名"，编译通过后再做接口和内容对齐，一个工装一次提交。

## 8. 文档关系

- 本文件：软件框架，跨工装共同约定。
- `software/AGENTS.md`：单个工程的开工指南，目录说明与本文对应。
- `software/docs/RDH生产测试工装需求文档.md`：需求，不描述代码结构。
- `documents/`：操作规程、硬件接线说明，引脚的事实来源。
- 本文只在共享目录维护，不在各工程里存副本；改框架要同时改本文件和 `skeleton/`。
