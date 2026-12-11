# FCT 工装软件框架

| 项目 | 内容 |
| --- | --- |
| 正本位置 | `D:\Project\fct_sw_framework\FCT工装软件框架.md` |
| 版本 | V1.1 |
| 日期 | 2026-12-11 |
| 适用 | RDH 09-FT 系列 FCT 工装（ESP32-S3 / ESP-IDF v5.5.3 / FreeRTOS） |
| 已落地 | 09-FT-03、09-FT-04、09-FT-05（均为 V1.0 形状，待按 V1.1 迁移） |
| 待迁移 | 09-FT-06 主板、09-FT-07 驱动板（按 V1.1 起步） |
| 历史版本 | `FCT工装软件框架_v1.0.md` |

本文件是各 FCT 工装软件工程的共同约定。工程代码与本文件冲突时，以本文件为准，改代码；
硬件引脚以各工装的《硬件接线说明》为准。命名、注释的通用规则仍遵循《XENO 嵌入式软件编程规范 v1.1》
和各工程 `software/AGENTS.md`，本文件只补充框架层面必须一致的部分。

V1.1 相对 V1.0 的变化：

- `TEST` 模式内部从"每拍推进子步骤"改成**测试阶段序列**：一个阶段 = 一次完整测试
  （如电源 → 外设 → 通讯），**阻塞执行**，返回 `bool`。
- 阶段推进只有一个入口 `app_test_advance()`；阶段函数不碰阶段号、不切模式、不置结果。
- 测试态只在操作员按起停键后终结，然后才 `run_exit` 输出结果；**结果态不是阶段**。
- 中止按 NG 处理（人为中止码），当拍结束本轮；V1.0 的"中止不算 NG"作废。
- 按键轮询归属改成"**谁等键谁 poll**"。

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
      ├─ app_test.c  app_test.h    阶段表 + 模式表 + 推进与结果输出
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

/* 一个测试阶段：一次完整测试，阻塞执行，返回本阶段是否通过 */
typedef struct
{
    bool (*run)(void);
    const char *name;      /* 阶段名，日志和 #FCT 用 */
    uint16_t ng_code;      /* 该阶段的默认 NG 码，1~99 */
} app_test_stage_t;

void app_test_task(void *p_arg);   /* 任务入口，供 app_rtos 创建 */
void app_test_poll(void);          /* 推进一拍：跑一个阶段，或在结果态等结束键 */
void app_test_set_ng_code(uint16_t code);  /* 阶段覆盖本轮 NG 码 */
void app_test_request_abort(void);         /* 阶段声明"操作员中止" */
```

约定：

- 只有 `IDLE`、`TEST` 两个**模式**；模式表 + `app_test_transition()` 是**唯一**的模式切换决策点，
  模式函数里不出现模式切换动作。
- `TEST` 内部是**测试阶段序列**：`g_stages[]` 的每一项是一次完整测试，`g_step` 是当前阶段下标；
  `g_step == APP_TEST_STAGE_COUNT` 表示阶段已跑完或已失败（进入结果态）。
- 阶段函数**阻塞执行**，返回 `bool` 表示本阶段是否通过。阶段函数**不得**修改 `g_step`、
  **不得**切换模式、**不得**写产线两线；它只做测试并返回结论。
- 阶段推进只有一个入口：`app_test_advance(g_step, pass)`。`pass == true` 进下一阶段；
  `false` 记本轮 NG 并直接跳到 `APP_TEST_STAGE_COUNT`（**失败即止**，后续阶段不再执行）。
- **结果态不是阶段**：阶段跑完或首个失败后进入，只等起停键；灯态由工装自定。
  测试态只有在操作员按了起停键之后才终结，然后再走 `run_exit` 输出结果。
- `run_enter` 只复位本轮状态（阶段下标、结果、NG 码、两线回 H,H、开轮日志），**不跑任何测试**。
- `run_exit` 按本轮结果输出：`drv_line_sig_set_result()` 写两线，`app_fct_result_ok/ng()` 后
  `app_fct_end()`；中止也按 NG 输出。
- **失败码**：默认取阶段表该项的 `ng_code`；需要别的码时，阶段在返回 `false` 之前调
  `app_test_set_ng_code()`。中止由 `app_test_request_abort()` 统一置为中止码。
- **中止**：等操作员输入的阶段读到起停键时调 `app_test_request_abort()` 并返回 `false`；
  本轮在**当拍**结束，不再等结束键。
- **按键轮询**：全工程只有测试任务一个 poll 者。`IDLE` 和结果态在每拍入口调 `drv_key_poll()`；
  **阻塞阶段在自己循环里按 10 ms 周期调 `drv_key_poll()`**，任务循环不再 poll。
- 任务里每拍只调一次 `app_test_poll()`；一拍周期由 `app_test.c` 自己的宏定义
  （如 `APP_TEST_TICK_MS 10`），不从 `board.h` 取。
- 测试项（霍尔、灯序列、CAN 交互等）是本工装内容，不在框架约束范围内。

`app_test.c` 的骨架形状（stage 表、推进、结果态、结果输出）：

```c
static const app_test_stage_t g_stages[] =
{
    { .run = app_test_stage_power, .name = "power", .ng_code = 1U },
    { .run = app_test_stage_comm,  .name = "comm",  .ng_code = 3U },
};
#define APP_TEST_STAGE_COUNT (sizeof(g_stages) / sizeof(g_stages[0]))

static void app_test_run_main(void)
{
    bool pass;

    /* 阶段没跑完：跑当前阶段，按返回值推进（唯一推进点） */
    if (g_step < APP_TEST_STAGE_COUNT)
    {
        pass = g_stages[g_step].run();
        g_step = app_test_advance(g_step, pass);
        return;
    }

    /* 结果态：测试动作已结束，灯态由工装定，等起停键终结测试态 */
}

static uint8_t app_test_advance(uint8_t step, bool pass)
{
    if (!pass)
    {
        g_round_ok = false;
        if (g_ng_code == 0U)
        {
            g_ng_code = g_stages[step].ng_code;
        }
        return (uint8_t)APP_TEST_STAGE_COUNT;   /* 失败即止 */
    }

    return (uint8_t)(step + 1U);
}
```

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
  `DRV_KEY_SAMPLE_PERIOD_MS`）。**谁等键谁调 `drv_key_poll()`**：`IDLE`、结果态和阻塞阶段
  都必须按 10 ms 周期调用，不能两处同时调（会重复采样、缩短消抖）。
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
- 只有 `app_test` 调它；开轮（`run_enter`）时 `set_idle()` 撤销上一轮结论，结束本轮（`run_exit`）时
  `set_result()` 定格结论，结论保持到下一轮开轮。
- 上电到 `gpio_config` 之间引脚悬空，依赖产线侧上拉保证读到 `H,H`，`board.h` 注释里写明这一点。
- 引脚宏在 `common/board.h`：`DRV_LINE_SIG_OK_GPIO`、`DRV_LINE_SIG_NG_GPIO`、
  `DRV_LINE_SIG_IDLE_LEVEL`。

### 3.4 `test/drv_led`：给操作员看的指示灯

框架只约定两件事：`drv_led_init()` 上电后灯全灭；`drv_led_clear()` 一次熄灭全部。
点亮接口随灯的类型各自实现，不强行统一：

- 离散 LED：`drv_led_set(uint32_t channel, bool on)`
- WS2812 灯带：`drv_led_set_pixel(uint32_t index, uint8_t r, uint8_t g, uint8_t b)` + `drv_led_refresh()`

灯态（待机、烧录中、等目检、结果、闪烁）由 `app_test` 的阶段和结果态决定，驱动不保存业务状态。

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
  结束前先 `result_ok()` / `result_ng()` 再 `app_fct_end()`。
- NG 码：`app_fct_result_ng()` 的错误码取本轮失败阶段的默认码，或阶段用
  `app_test_set_ng_code()` 覆盖后的码；中止也走 NG，用中止码。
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
- 任务循环每拍只调 `app_test_poll()` 后延时；按键由"正在等键的一方"自己 poll（见 §3.1、§3.2）。
- 不做周期心跳日志；调试打印用完即删。

## 4. 行为约定（跨工装一致）

1. 上电：初始化外设 → 两线 `H,H` → `IDLE`，灯全灭（工装可保留自己的待机灯，如 05 白常亮）。
2. 开轮：`IDLE` 下操作键按下边沿 → （上报侧允许时）`app_fct_start()` → `TEST`；
   `run_enter` 里两线回 `H,H`、复位阶段下标与结果。
3. 测试中：阶段按表顺序执行；阶段可以阻塞，阻塞期间自己 poll 按键并让出 CPU；
   判定键只锁存结论，**不**写产线两线；写两线只发生在结束本轮时。
4. 结果态：阶段全过或首个失败后进入；灯态由工装定（结果色、失败闪烁等），等操作键；
   测试态只有按了操作键才终结。
5. 结束：`TEST` 下操作键 → `run_exit` 写 `set_result(pass)` → 上报终值 `result_ok/ng`
   → `app_fct_end()` → 回 `IDLE`，结论保持在两线上，直到下一轮开轮才撤销。
6. 中止：等输入的阶段读到操作键 = 中止，按 NG 处理（人为中止码），当拍结束本轮，
   不再等第二次按键。
7. 长耗时：阶段可以阻塞（下载、擦写），但必须内部按块让出 CPU；阻塞期间按键不响应是
   可接受的，需在阶段函数的注释里写明；按键、指示、两线的路径上不得出现无让出的长等待。

## 5. 命名、注释与文件约定

- 单元按**职责**命名：`key`（按键）、`line_sig`（产线信号）、`led`（指示）、`hall`（被测对象），
  不按器件型号命名，也不允许同一职责两种叫法（`button`/`key`、`indicator`/`ws2812`、`proio`）。
- 函数：`drv_<unit>_<action>()`、`app_test_<action>()`、阶段函数 `app_test_stage_<name>()`；
  类型 `snake_case_t`；宏大写。
- 文件内私有全局 `g_` 前缀，日志标签 `g_tag`。
- 每个对外 `.c` 配同名 `.h`；头文件有 `#ifndef __XXX_H` 保护和 `extern "C"`。
- 对外接口写 Doxygen：用途、参数、返回值、单位、调用上下文；阶段函数要写清"阻塞多久、
  期间是否响应按键"。
- 注释用中文；改代码同步改注释；不用的代码删掉。
- 源文件 UTF-8（无 BOM），缩进 4 空格，走 `.clang-format`。

## 6. 新工装接入清单

1. 复制 `skeleton/` 成新工程，改根 `CMakeLists.txt` 的 `project()` 和 `PROJECT_VER`。
2. 改 `common/board.h`：引脚、有效电平；删掉本工装没有的单元。
3. 改 `common/app_version.h` 的 `APP_PROJECT_NAME`。
4. 改 `fct/app_fct.h` 的 `APP_FCT_TOOL_NUM`（按工装铭牌）。
5. 写 `test/app_test.c`：在 `g_stages[]` 里按顺序填本工装的测试阶段（每项一次完整测试、
   阻塞执行、返回 `bool`，同时填 `name` 和默认 `ng_code`）；判定规则、灯态写在阶段和结果态里；
   没有的按键从 `drv_key_id_t` 删掉。
6. 需要新硬件就加 `test/drv_<dut>.c/.h`，引脚加到 `board.h`。
7. 更新 `main/CMakeLists.txt` 的 SRCS，`INCLUDE_DIRS` 保持 `"."`。
8. 更新 `AGENTS.md` 的目录说明。
9. 在 `software/` 下用 `.agents/skills/esp-idf-build/scripts/build.cmd` 编译通过。

`skeleton/` 是一个能直接编译的最小工程：`rtos/`、`fct/`、`drv_key`、`drv_line_sig`、
`drv_led` 都是真实现，`board.h` 的引脚和 `app_test.c` 的阶段表带 `TODO`，复制后按上面
第 1~9 步替换即可。`app_test.c` 已经按 V1.1 形状写好：阶段表、`app_test_advance()`、
结果态和 `run_exit` 都在，只需要换阶段内容。

## 7. 迁移状态

| 工装 | 状态 | 说明 |
| --- | --- | --- |
| 09-FT-03 | V1.0 落地，待按 V1.1 迁移 | `test/` 四单元 + `drv_hall`；只有起停键；当前按"每拍推进"实现 |
| 09-FT-04 | V1.0 落地，待按 V1.1 迁移 | `test/` 四单元；起停键 + OK/NG 判定键；当前按"每拍推进"实现 |
| 09-FT-05 | V1.0 落地，待按 V1.1 迁移 | 04 的单元 + `can`/`dut_if`/`swd`/`flasher`/`image`/`chip` + `fct/`；烧录、CAN、目检将改写成阶段 |
| 09-FT-06 | 待迁移 | `test/drv_test`、产线在 `line/`（有 `app_line`）、无 `common/` |
| 09-FT-07 | 待迁移 | 同 05 形状 |

迁移时优先做"文件搬家 + 改名"，编译通过后再做接口和内容对齐，一个工装一次提交；
V1.0 → V1.1 的差异集中在 `test/app_test.c` 的内部形状，`drv_*` 和 `fct/` 不用动。

## 8. 文档关系

- 本文件：软件框架，跨工装共同约定；历史版本见同目录 `FCT工装软件框架_v1.0.md`。
- `software/AGENTS.md`：单个工程的开工指南，目录说明与本文对应。
- `software/docs/RDH生产测试工装需求文档.md`：需求，不描述代码结构。
- `documents/`：操作规程、硬件接线说明，引脚的事实来源。
- 本文只在共享目录维护，不在各工程里存副本；改框架要同时改本文件和 `skeleton/`。
