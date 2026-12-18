# AGENTS.md

本文件是 AI 在本仓库工作的入口，规定“当前仓库是什么、边界在哪里、应该怎么改”。详细的架构
模式见 [MODULE_DESIGN.md](MODULE_DESIGN.md)，编码和注释规范见
[CODING_STYLE.md](CODING_STYLE.md)，模块清单和 demo 用法见 [README.md](README.md)。

## 1. 先读什么

开始任务前至少阅读本文件；改代码前还要阅读目标文件的公共头、实现和对应 port 文件。非平凡
改动再按需阅读：

- 架构或接口怎么设计：`MODULE_DESIGN.md`；
- 命名、文件结构、注释和格式：`CODING_STYLE.md`；
- 接入 ESP32 demo：`demo/esp32s3_demo/README.md` 和目标 `common/manifests/*.cmake`；
- 接入 STM32 demo：`demo/stm32f1_demo/README.md`。

判断“当前是什么”时，按以下依据：

1. 用户本轮明确要求；
2. 当前代码、公共头、demo 的 CMake/manifest（实现现状）；
3. 本文件的工作规则；
4. `MODULE_DESIGN.md`、`CODING_STYLE.md`；
5. 模块 README、demo 集成教程；
6. `docs/superpowers/` 和 `reference/` 仅作历史或第三方参考，不是现行规范。

如果规则文档和代码现状不一致，不要猜：以当前公共头和实际目录确认现状，在回复中指出差异。
不要为了“符合旧文档”而擅自重构无关代码，也不要把历史设计当成当前接口。

## 2. 当前仓库事实

- **`modules/` 是模块库，不是完整固件。** 模块可以被复制到实际工程；不要把 `modules/`
  当成一个工程整体编译，也不要假设所有模块能同时链接。
- **两个 demo 是构建入口。** `demo/esp32s3_demo` 是 ESP-IDF 5.x 工程，当前可构建；
  `demo/stm32f1_demo` 是 Keil MDK 的 F1 裸机工程，当前只接入了 `utility`。ESP32 demo
  实际编译哪些模块，以 `demo/esp32s3_demo/main/CMakeLists.txt` 的 `DEMO_MODULES` 和
  `common/manifests/` 为准。
- **没有自动化测试。** 验证依赖 demo 构建、静态检查和用户上板确认；不要声称未运行的构建
  或未执行过的测试已经通过。
- **BLE 和 Web OTA 在 demo 内。** 它们分别位于 `demo/esp32s3_demo/main/ble/` 和
  `main/web_ota/`；仓库没有 `modules/ble/`、`modules/ble_log/`。不要把 demo 功能层当成
  模块，也不要因为旧文档提到它们就恢复这些目录。
- **模块按能力分类。** `modules/` 下分为 `drivers/`、`protocols/`、`services/`、
  `components/`、`utils/`；模块完成度不同，`mqtt` 和 `uart` 仍是未完成代码。模块清单和
  平台 port 现状以 `README.md` 的模块表、模块 `port/` 接口头和 `platform/` 实现为准。
- **共享接口与示例分离。** SPI/I2C/UART/CAN 共享接口头在 `framework/include/`，`.c` 移植
  模板在 `examples/port_examples/`；模块集成示例和 service-table 参考代码在 `examples/`，
  它们都不是 `modules/` 下的模块。`platform/mcu/` 存放已有 MCU 平台 port 实现，
  `platform/os/` 存放 OS 适配；模块 `port/` 只保留接口头和 getter 声明；当前 STM32F1 demo
  仍只接入 `utility`。`framework/include/` 还包含 `ef_error.h` 和 `os/` 下的 OS 抽象接口；
  FreeRTOS 实现已在 `platform/os/freertos/` 并接入 ESP32 demo，baremetal 实现已在
  `platform/os/baremetal/` 并接入 STM32F1 demo。ESP32 demo 应用层的任务创建、延时和 BLE
  日志互斥锁也通过框架 `os_task`、`os_time`、`os_mutex` 接口，ESP-IDF 专属功能仍直接使用
  ESP-IDF API。
- **`reference/` 是只读参考资料。** 不要修改、迁移或把它们接入构建，除非用户明确要求。
- **`docs/superpowers/` 是历史资料。** 其中的方案可能已被后续提交推翻，不能直接当作当前
  架构规范。
- `build/` 是生成目录；不要修改，也不要把构建产物纳入实现。

## 3. 工作边界

- 一次只处理一个模块或一个明确目标；跨模块修改必须是任务本身需要，或用户明确要求。
- 修改前先读文件；针对代码优先做小范围、可审阅的修改。整文件重写只用于用户明确要求
  重写，或文件本身必须整体替换的场景。
- 保留现有公共 API 和可调用行为。若确实需要破坏性修改，先说明影响范围并让用户确认；同时
  更新所有调用点、demo 接入和文档。
- 不顺手重构、批量重命名、回填无关注释或格式化旧代码。旧文件保留其局部风格，新代码遵守
  `CODING_STYLE.md`。
- 不引入外部依赖。模块新增代码只依赖 C 标准库、本仓库已使用的 ESP-IDF/FreeRTOS 头文件或
  对应平台的 HAL 头文件。不得为了省事引入未要求的第三方库。
- 不擅自提交、推送、改分支或改写历史。只做用户要求的修改；不要修改 `reference/`、
  `build/`、第三方源码和历史设计文档。
- 用户要求修改文档、整理目录或重写文件时，按用户范围执行；这条优先于“默认优先小改”。

## 4. 架构底线

- 模块通常按 `include/`（公共 API 和类型）、`core/`（硬件无关逻辑）、`port/`（平台接口）
  分层。`core/` 不得包含平台 SDK 头文件或直接操作 GPIO、SPI、I2C、CAN、UART、RMT 等外设；
  平台差异由 `platform/mcu/<vendor>/<series>/<模块>/` 中的实现提供，模块 `port/` 只保留接口和
  getter 声明。模块 core/port 接口需要互斥、信号量、时间或临界区时，使用
  `framework/include/os/` 的 OS 接口；不要在模块代码里直接包含 FreeRTOS 或写运行环境判断。
  ISR 中释放信号量使用 `os_sem_give_from_isr(..., &woken)`，并在 ISR 退出时调用
  `os_yield_from_isr(woken)`，或在平台 ISR 回调中把 `woken` 返回给调度器。
- 模块公共头是调用方契约。应用依赖公共 API，不应包含 `core/` 的内部头。`port/` 是否对
  调用方可见由注入方式决定：编译期 getter 模式由 core 在 `init()` 中获取 driver，应用不
  接触 port；运行时 config 注入模式由应用/组装层取得接口并传入 config（例如 `canif_demo`
  显式传入 CanIf port，EEPROM 传入 SPI/I2C transport）。后一种情况需要包含对应接口头或
  调用该模块的 getter，这是受控的组装依赖，不能变成绕过注入接口直接写平台 SDK。
- 硬件参数（引脚、外设实例、波特率、总线号、HAL handle 等）放在 `platform/` 下具体平台的
  port 实现 `.c` 中，用文件顶部 `#ifndef ... #define ...` 宏给出默认值，允许编译选项覆盖。
  **port 的 init 接口不得把硬件配置作为参数从调用方传入。**
- 多实例端口接口可以使用 `int (*init)(void *ctx)`；`ctx` 是该实例的上下文，不能理解为
  接收引脚号或外设配置。单实例常见形式仍是 `int (*init)(void)`。Core 的 `xxx_init()` 可以
  接收模块级/逻辑级配置，也可以完全无参数；以公共头为准。
- 硬件能力通常通过函数指针驱动表 + `xxx_port_get_driver()` 提供；需要运行时替换传输方式
  或注入外部能力时，可以把驱动/传输接口放进 config 或 init 配置（如 EEPROM 的 transport、
  日志驱动、ISO-TP 的发送回调）。不要为了“统一”强行改造已有模块的注入方式。
- 单实例模块使用模块级状态（静态全局变量带 `g_` 前缀）；多实例模块使用调用方分配的 handle
  或模块定义的句柄。共享状态必须在公共头写清线程模型、生命周期和并发约束。
- 模块不创建任务，也不提供内置任务循环或 `*_task()` 入口。需要周期推进的模块提供
  `process`、`scan`、`update` 等单步入口，由应用在主循环或自己的 RTOS 任务中调用；任务、周期、
  栈和优先级由应用决定。RTOS 应用组装层（Runtime Integration）可使用
  `framework/include/os/os_task.h` 的 `os_task_create()`；该能力不保证裸机支持，不是跨运行
  环境契约。模块不得调用该接口。
- 回调可能来自配置表（如 key）或独立注册函数（如 ISO-TP 接收回调），以模块公共头为准。
  回调运行上下文必须写在公共头中；回调内不阻塞、不长时间占用中断上下文。
- 当前 CAN 组合关系：UDS/ISO-TP 这条链路以 `canif` 作为 CAN 控制器入口；ISO-TP 通过发送
  回调发送；UDS 在应用层先配置 ISO-TP，再初始化自己的 ISO-TP handle；CAN 接收由 CanIf 的
  Rx PDU 回调送入 UDS/ISO-TP。**但 `odrive_can` 目前仍通过自己的 `can_port_driver_t` 和
  TWAI port 初始化控制器，尚未接入 CanIf。** 两者不能同时初始化同一个 TWAI 控制器。新增
  CAN 上层协议优先复用 CanIf 或有意识地与它共用控制器；迁移 ODrive 是独立任务，不要顺手做。
  不要让上层模块重复初始化控制器，也不要把 CanIf 的控制器初始化搬进 UDS。
- 模块间共享的公共总线接口类型在 `framework/include/` 汇总（当前被部分模块使用），但
  `canif` 有自己的 `canif_port_t`，其他模块也有专用 port 接口。新接口先查已有头文件，不要
  复制同名类型；确有专用需求时用模块前缀定义并在 port 头中声明。

## 5. 构建与验证

ESP32 demo：

```powershell
$env:IDF_PATH = "C:\path\to\esp-idf"
.\demo.ps1 -Demo esp32s3_demo -Action build
.\demo.ps1 -Demo esp32s3_demo -Action flash-monitor -Port COM5
```

STM32F1 demo（需要 Keil）：

```powershell
.\demo\stm32f1_demo\build.ps1 -Action build
```

规则：

- 当前环境没有 `IDF_PATH`、IDF 或 Keil 时，不能把工具链缺失当成代码错误；如果无法验证，
  在结果中明确说明未构建/未上板。
- 只有被 demo 选中的模块才参与编译。改了一个未接入 demo 的模块，不要默认它已通过编译验证。
- 不要为了“验证一下”擅自把新模块加入 ESP32 demo 的 `DEMO_MODULES`，也不要修改 demo 的硬件
  配置来拟合本机板卡；需要接入时按 demo 接入教程说明步骤，或请用户确认。
- 修改 `DEMO_MODULES`、manifest、`PRIV_REQUIRES` 或编译宏后，ESP-IDF 需要重新 configure。
- 构建 demo 可以用于验证已接入模块；不要在未获用户明确要求时执行烧录、擦除 Flash、
  `fullclean`、修改设备或破坏性操作。
- 任何运行结果、编译结果和未验证项都要如实报告，不能把静态检查冒充构建通过。

## 6. 代码和注释红线

- 对话、文档、代码注释用中文；标识符、宏、类型名按 `CODING_STYLE.md` 的英文命名规则。
- 新代码使用 Allman 风格（`{`、`}` 独占一行）；类型 typedef 为 `_t`；头文件用
  `#ifndef __FILENAME_H_` / `#define __FILENAME_H_`，不用 `#pragma once`；新 `.c/.h` 使用
  `Includes / Macros / Typedefs / Prototypes Of Local Functions / Global Variables /
  Exported Functions / Static Functions / EOF` 分区。
- 新增或修改的函数（包括 static 函数）必须在定义前写 Doxygen 注释；公共头中的对外 API
  必须有完整的 `@brief`、每个参数的 `@param`、非 void 返回值的 `@return` 及错误码含义。
  已有函数没有注释时，不因无关任务回填。
- 在 `if` / `else if` / `else` / `switch` 分支、状态机、协议解析、错误处理、超时重试、
  边界判断和循环中的 `break` / `continue` / 提前 `return` 处，必须写简洁注释说明条件、
  原因或结果；参与分支或跨分支使用的变量说明含义、单位或范围。注释不要复述代码。
  “减少注释”不等于省略规范要求的 Doxygen 和分支说明。
- 遵循目标文件已有局部风格；不要为统一空格、section 拼写或旧命名而重排无关行。
- 公共 API 变更时同步更新公共头注释、实现、所有调用点、demo/manifest，以及仍描述该接口的
  当前文档；不要只改 `.c` 而把旧签名留在文档里。

## 7. ESP32 demo 接入规则

- 模块接入走 `demo/esp32s3_demo/common/manifests/<模块名>.cmake`，不是每个模块自己加
  `CMakeLists.txt`；不要在 `common/demo_modules.cmake` 中写死单个模块。
- 清单通常列该模块的 `core/` 源文件、`include/`/`port/` 头文件目录、`platform/` 下对应平台的
  port 源文件和仓库内模块依赖。模块位于 `modules/<分类>/<模块>/`，平台实现位于
  `platform/mcu/<vendor>/<series>/<模块>/`；模块名本身仍是短名。集成示例在 `examples/`，不要
  默认列入。
- 顶层模块名写 `main/CMakeLists.txt` 的 `DEMO_MODULES`；仓库内依赖写清单的
  `DEMO_MODULE_DEPENDS`；ESP-IDF 组件依赖写 `idf_component_register` 的 `PRIV_REQUIRES`，
  两类依赖不要混淆。
- 路径优先用 `${DEMO_MODULE_ROOT}` 拼模块路径，用 `${DEMO_PLATFORM_ROOT}` 拼平台实现路径，
  共享接口头或 OS 接口用 `${DEMO_FRAMEWORK_ROOT}`。运行环境由 `DEMO_OS` 和
  `common/demo_os.cmake` 选择，OS 实现不写成模块清单；模块使用 `os_*` 时在
  `DEMO_MODULE_INCLUDES` 中加入 `${DEMO_FRAMEWORK_ROOT}/include`，demo main 应用层使用
  `os_*` 时由 main 组件在 `target_include_directories` 中加入 `${DEMO_FRAMEWORK_ROOT}/include`。
  模块清单完整列出自己的源文件，不要依赖 glob。
- `examples/` 下的移植模板不是模块，也不参与构建；不要把它们加入 `DEMO_MODULE_FILES`。
- BLE 和 Web OTA 是 demo 功能层，源文件在 `main/CMakeLists.txt` 中显式维护；不要把它们
  改造成模块清单，除非用户明确要求重构。

## 8. 文档维护

文档必须随代码一起维护，尤其是用户最容易遇到的“结构已经变了、说明还停在旧版本”的问题。

- 增删顶层模块、修改模块用途/平台 port、调整构建入口或 demo 状态时，更新 `README.md` 的
  模块表和目录说明。
- 修改工作流程、当前仓库事实或 agent 边界时，更新本文件；不要把 `MODULE_DESIGN.md`、
  `CODING_STYLE.md` 的内容整段复制进来，保持“一处定义、其他文档引用”。
- 修改分层、注入方式、初始化/实例模型或跨模块依赖时，更新 `MODULE_DESIGN.md`。
- 修改命名、文件结构、Doxygen、注释或格式规则时，更新 `CODING_STYLE.md`。
- 修改 demo 的 manifest/CMake/接入流程时，更新对应 demo 的 `README.md`。
- 修改模块公共 API 或协议行为时，更新模块头文件注释、模块 README/协议文档（若存在）。
- `docs/superpowers/` 不作为规范文档修改；它们是历史记录。`reference/` 和第三方来源的
  README 不改。不要为临时任务新建顶层说明文档，除非用户明确要求。

## 9. 完成前检查

1. 只改了用户要求的模块/文档，没有混入无关重命名或重构。
2. 公共 API、实现、port、demo 接入和文档之间没有遗留旧签名或旧名称。
3. 新增/修改函数有符合 `CODING_STYLE.md` 的 Doxygen；关键分支有说明。
4. 架构边界没有被破坏：core 不直接碰平台硬件，port 不接收硬件配置，模块不创建任务、
   不提供任务入口。
5. 能构建的 demo 已按环境实际构建；未构建、未烧录、未验证的部分在结果中明确说明。
6. 文档结构和事实与实际目录一致，未把 `ble`、`web_ota`、`examples/` 示例或共享接口头
   误写成普通模块。
