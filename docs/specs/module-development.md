
# Embedded Software Framework

# Module Development Specification

| 属性     | 内容                             |
| -------- | -------------------------------- |
| Document | Module Development Specification |
| Version  | 1.0                              |
| Status   | Draft                            |
| Language | C99                              |

---

## 1. 文档目的

本文档定义框架软件模块的设计、开发、组织和交付规范。

所有纳入 Embedded Software Framework 的模块均应遵循本文档。

规范的目的：

1. 统一模块目录和源代码组织。
2. 明确模块功能边界和依赖关系。
3. 统一公共 API 设计方式。
4. 规范模块配置和初始化流程。
5. 明确模块与硬件、RTOS 的隔离方式。
6. 提高模块的可移植性、可测试性和可维护性。

---

## 2. 模块基本定义

### 2.1 模块定义

模块（Module）是具有独立功能职责、明确接口边界和独立实现的最小软件复用单元。

一个模块应当：

- 提供相对完整的软件能力。
- 具有明确的功能职责。
- 通过公共 API 对外提供服务。
- 隐藏内部实现细节。
- 明确外部依赖。
- 能够独立编译和测试。

模块不等同于 RTOS Task。

模块可以由一个或多个任务调用，也可以由裸机主循环调用。

模块不一定需要独立线程，也不一定需要独立运行入口。

### 2.2 模块分类

模块按照功能职责分为：

| 类型       | 职责               | 示例             |
| ---------- | ------------------ | ---------------- |
| Utils      | 通用算法和数据结构 | CRC、FIFO        |
| Drivers    | 硬件访问           | CAN、UART、Flash |
| Protocols  | 协议和通用机制     | CAN TP、UDS      |
| Services   | 系统级通用服务     | Logger、OTA      |
| Components | 独立功能组件       | Motor、Display   |

模块分类用于组织代码和管理依赖，不限制具体实现方式。目录上按 `modules/utils/`、
`modules/drivers/`、`modules/protocols/`、`modules/services/`、`modules/components/` 组织，
每个模块位于 `modules/<分类>/<模块>/`。

---

## 3. 模块设计原则

### 3.1 高内聚

模块内部的函数、数据和状态应围绕同一个功能职责组织。

不应将多个无直接关系的功能放在同一个模块中。

### 3.2 低耦合

模块之间只能通过明确的公共 API 交互。

不得直接访问其他模块的私有变量或内部数据结构。

### 3.3 单一职责

一个模块应具有清晰的功能边界。

例如：

- CAN 负责 CAN 设备访问。
- CAN TP 负责多帧传输。
- UDS 负责诊断协议。
- OTA Manager 负责升级流程管理。

不应将上述所有功能合并为一个 CAN 模块。

### 3.4 平台无关

通用模块不得直接依赖：

- MCU 寄存器。
- MCU 厂商 HAL 类型。
- 特定 RTOS API。
- 特定编译器专属语法。

存在外部依赖时，应通过公共接口或 Port 隔离。

### 3.5 资源可控

模块应明确：

- 静态内存占用。
- 缓冲区容量。
- 最大并发数量。
- 是否使用动态内存。
- 调用周期和上下文要求（模块自身不创建任务）。
- 是否存在阻塞操作。

默认优先采用静态内存分配。

### 3.6 可测试

模块应尽可能支持独立测试。

纯软件模块应支持 Host PC 编译和运行。

存在外部依赖的模块应支持通过 Mock 或 Stub 替换依赖。

---

## 4. 模块目录规范

### 4.1 标准目录

模块推荐采用以下目录结构：

```text
modules/<分类>/<module_name>/
│
├── CMakeLists.txt
├── README.md
│
├── include/
│   └── module_name.h
│
├── core/
│   ├── module_name.c
│   └── module_name_internal.h
│
├── port/
│   └── module_name_port.h
│
├── config/
│   └── module_name_config.h
│
└── tests/
    └── test_module_name.c
```

目录说明：

| 目录或文件     | 职责                   |
| -------------- | ---------------------- |
| CMakeLists.txt | 模块构建定义           |
| README.md      | 模块说明和使用文档     |
| include        | 对外公共接口           |
| core           | 模块内部实现           |
| port           | 外部依赖抽象接口       |
| config         | 模块默认配置和配置定义 |
| tests          | 模块单元测试           |

不要求所有模块都必须包含全部目录。

纯算法模块可以省略 port 和 config。

不需要独立配置的模块可以省略 config。

### 4.2 文件命名

模块相关文件应使用统一模块前缀。

例如 Motor：

```text
motor.h
motor.c
motor_internal.h
motor_port.h
motor_config.h
```

禁止在同一框架内出现大量缺乏模块前缀、容易产生冲突的通用文件名。

### 4.3 公共头文件

每个模块应提供一个主要公共头文件。

例如：

```c
#include "motor.h"
```

公共头文件应只暴露外部使用所需的内容：

- 公共数据类型。
- 公共枚举。
- 公共配置结构。
- 公共 API。
- 必要的接口声明。

不得暴露：

- 私有变量。
- 内部状态结构。
- 内部算法函数。
- 仅供模块内部使用的宏。
- 不必要的第三方类型。

---

## 5. 公共 API 设计规范

### 5.1 命名规范

统一使用小写字母和下划线。

推荐格式：

```c
module_function_name()
```

例如：

```c
motor_init();
motor_start();
motor_stop();
motor_set_speed();
motor_get_status();
```

数据类型：

```c
motor_status_t
motor_config_t
motor_state_t
```

宏定义：

```c
MOTOR_MAX_SPEED
MOTOR_STATE_RUNNING
```

### 5.2 API 职责

公共 API 应当围绕模块功能设计。

建议区分：

| API 类型 | 示例               |
| -------- | ------------------ |
| 初始化   | motor_init()       |
| 控制     | motor_start()      |
| 参数设置 | motor_set_speed()  |
| 数据获取 | motor_get_status() |
| 周期处理 | motor_process()    |
| 事件处理 | motor_on_event()   |
| 资源释放 | motor_deinit()     |

不要求所有模块都实现上述全部接口。

### 5.3 API 返回值

涉及可能失败的操作，应返回统一错误码。

例如：

```c
ef_err_t motor_start(void);
```

返回值必须具有明确语义。

不应将具体平台的错误码直接暴露到公共 API。

### 5.4 参数设计

公共 API 应明确：

- 输入参数是否合法。
- 指针是否允许为空。
- 缓冲区长度要求。
- 参数单位。
- 数据有效范围。
- 调用上下文限制。

例如：

```c
ef_err_t motor_set_speed(float speed_rpm);
```

必须明确速度单位为 RPM，而不是只使用含义不明确的 speed。

### 5.5 数据结构

公共结构体应仅包含外部需要访问的数据。

例如：

```c
typedef struct
{
    float speed_rpm;
    float torque_nm;
    uint8_t state;

} motor_status_t;
```

内部控制变量应保留在模块内部。

如果需要隐藏完整实现状态，可以使用不透明句柄或由调用方提供存储空间的方式，但应考虑 C 语言环境下的内存管理和类型安全。

---

## 6. 模块配置规范

模块配置分为编译期配置和运行期配置。

### 6.1 编译期配置

用于确定模块的功能、资源和实现选项。

例如：

```c
#define MOTOR_ENABLE_FILTER       1
#define MOTOR_ENABLE_PROTECTION   1
#define MOTOR_MAX_CHANNELS        2
```

编译期配置应具有默认值。

配置项应说明：

- 配置名称。
- 默认值。
- 允许范围。
- 配置含义。
- 是否影响公共 API 或资源占用。

### 6.2 运行期配置

用于初始化时确定模块运行参数。

例如：

```c
typedef struct
{
    float max_speed_rpm;
    float max_torque_nm;
    uint32_t timeout_ms;

} motor_config_t;
```

初始化接口：

```c
ef_err_t motor_init(const motor_config_t *config);
```

运行期配置必须明确其生命周期。

如果模块需要长期使用配置数据，应在初始化时复制配置内容，或者明确要求调用方保证配置对象在模块运行期间持续有效。

### 6.3 配置管理原则

1. 每个模块管理自己的配置项。
2. 框架全局配置不得包含所有模块的业务参数。
3. 不允许在源代码中散布大量不可配置的资源参数。
4. 配置项应避免无意义的重复。
5. 编译期配置与运行期配置不得混淆。

---

## 7. Port 设计规范

### 7.1 Port 定义

Port 是模块对外部能力的抽象接口。

它用于隔离模块与具体硬件、运行环境或其他外部实现之间的依赖。

Port 本身不负责业务逻辑。

### 7.2 适用范围

以下场景适合采用 Port：

- 硬件访问。
- 不同平台的差异化实现。
- 操作系统能力适配。
- 可替换的外部服务。
- 需要 Mock 的外部依赖。

纯软件算法模块不需要为了形式统一而创建 Port。

### 7.3 Port 接口定义

推荐使用结构体和函数指针定义接口。

例如：

```c
typedef struct
{
    void *context;

    ef_err_t (*init)(void *context);

    ef_err_t (*send)(void *context,
                     uint32_t id,
                     const uint8_t *data,
                     uint8_t length);

} can_port_ops_t;
```

模块通过接口访问外部能力。

```c
typedef struct
{
    const can_port_ops_t *ops;
    void *context;

} can_port_t;
```

### 7.4 Port 实现

具体平台提供对应实现。

例如：

```text
platform/
└── mcu/
    ├── stm32/
    │   └── stm32f4/
    │       └── can/
    │           └── can_port_stm32f4.c
    │
    └── apm32/
        └── apm32f4/
            └── can/
                └── can_port_apm32f4.c
```

同一接口在不同平台上必须保持一致的行为语义。

### 7.5 Port 设计约束

1. Port 接口不得暴露具体 MCU 厂商类型。
2. Port 接口应明确错误处理。
3. Port 接口应明确执行上下文。
4. Port 不应重复定义已有模块的公共 API。
5. Port 的实现应由具体平台提供。
6. 平台能力不足时应明确返回不支持。

### 7.6 Port 与模块公共 API 的区别

两者的目的不同：

- Public API：模块向外提供什么能力。
- Port API：模块需要外部提供什么能力。

不得将两者混为一谈。

---

## 8. 初始化与生命周期规范

### 8.1 初始化

有初始化需求的模块应提供初始化 API。

例如：

```c
ef_err_t can_init(const can_config_t *config);
```

初始化应完成：

- 配置检查。
- 内部状态初始化。
- 缓冲区初始化。
- 外部依赖检查。
- 必要资源申请。

### 8.2 重复初始化

模块必须明确重复初始化的行为。

推荐在已初始化时返回：

```c
EF_ERR_ALREADY_INIT
```

如果支持重新配置，则应通过明确的重新配置接口完成。

### 8.3 反初始化

存在需要释放的外部资源时，应提供反初始化接口。

```c
ef_err_t can_deinit(void);
```

静态资源模块不一定需要提供反初始化接口。

### 8.4 初始化顺序

模块依赖关系决定初始化顺序。

例如：

```text
Core
  |
  v
OS / HAL
  |
  v
CAN
  |
  v
CAN TP
  |
  v
UDS
  |
  v
OTA
```

初始化顺序由系统初始化代码或应用层明确管理。

第一版框架不强制使用自动注册和自动初始化机制。

---

## 9. 运行与执行上下文规范

### 9.1 周期处理接口

需要周期执行的模块应优先提供非阻塞处理函数。

例如：

```c
void modem_process(void);
```

由 Application 根据运行环境进行调度。

裸机：

```c
while (1)
{
    modem_process();
}
```

RTOS：

```c
void ModemTask(void *argument)
{
    for (;;)
    {
        modem_process();
        os_time_delay_ms(10);
    }
}
```

### 9.2 任务管理

模块不创建任务，也不提供内建任务循环或 `*_task()` 入口。需要周期推进时，模块提供
`process` / `scan` / `update` 等单步入口，由 Application 或 Runtime Integration 根据运行环境
决定在主循环还是任务中调用，并决定任务栈、优先级和执行周期。

任务创建权属于 Application 或 Runtime Integration。RTOS 应用组装层可以通过
`framework/include/os/os_task.h` 的 `os_task_create()` 创建任务；这是 RTOS 侧的实现选择，
不是跨运行环境的业务契约。裸机不提供任务调度，`os_task_create()` 返回 `EF_ERR_NOT_SUPPORT`。
跨运行环境复用的业务逻辑不得依赖任务创建，也不应假设调用方一定是任务。

### 9.3 ISR 约束

模块必须明确公共 API 的调用上下文。

例如：

```c
ef_err_t can_send(...);       /* Task / Main Loop */

ef_err_t can_send_isr(...);   /* ISR */
```

ISR 可调用接口必须满足：

- 不阻塞。
- 不进行不可控的长时间运算。
- 不调用普通任务上下文专用 API。
- 不进行不安全的动态内存分配。

在 ISR 中通过 `os_sem_give_from_isr()` 释放信号量时，接口只通过输出参数报告是否唤醒了
更高优先级任务；模块应在 ISR 退出前调用 `os_yield_from_isr()`，或者由平台 ISR 回调把该
标志返回给调度器。

如果模块不支持 ISR 调用，应在 README 和 API 注释中明确说明。

### 9.4 并发访问

模块必须说明是否支持多任务并发调用。

需要保护内部共享状态时，可以采用：

- OS Mutex。
- 临界区。
- 原子操作。
- 单生产者单消费者队列。
- 事件投递。

模块通过 `framework/include/os/` 中的 OS 接口使用互斥锁、信号量和临界区，不得直接包含
FreeRTOS 头文件或按运行环境分支；具体实现由 `platform/os/<runtime>/` 提供。

裸机实现必须明确其并发保护策略，不能默认认为所有函数天然线程安全。

---

## 10. 错误处理规范

### 10.1 统一错误码

模块应使用框架统一错误码：

```c
typedef enum
{
    EF_OK               = 0,

    EF_ERR_INVALID_ARG  = -1,
    EF_ERR_NOT_INIT     = -2,
    EF_ERR_BUSY         = -3,
    EF_ERR_TIMEOUT      = -4,
    EF_ERR_NO_RESOURCE  = -5,
    EF_ERR_NOT_SUPPORT  = -6,
    EF_ERR_IO           = -7,
    EF_ERR_STATE        = -8,
    EF_ERR_UNKNOWN      = -9,
    EF_ERR_ALREADY_INIT = -10,

} ef_err_t;
```

当前实现头文件位于 `framework/include/ef_error.h`。

实际项目可以根据框架需要扩展，但不得随意改变已有错误码的语义。

### 10.2 错误处理原则

1. 不得静默忽略关键错误。
2. 不得通过返回成功掩盖底层失败。
3. 模块应区分参数错误、资源错误和硬件错误。
4. 错误恢复策略应明确。
5. 日志输出不得代替错误返回值。

---

## 11. 依赖管理规范

### 11.1 模块依赖

模块只能依赖其明确声明的其他模块。

例如：

```text
UDS
 |
 v
CAN TP
 |
 v
CAN
```

### 11.2 禁止循环依赖

不允许出现：

```text
Module A -> Module B
Module B -> Module A
```

如两个模块需要互相通知，应考虑：

- 回调接口。
- 事件机制。
- 上层组合。
- 独立接口模块。

### 11.3 依赖最小化

模块只应依赖实际需要的能力。

例如 CRC 不得依赖 OS Abstraction。

CAN 驱动不应依赖 UDS。

Motor 不应直接依赖具体 STM32 HAL。

---

## 12. 内存管理规范

### 12.1 默认静态分配

模块优先采用：

- 静态全局对象。
- 调用方提供内存。
- 固定容量缓冲区。
- 编译期确定的数组。

### 12.2 动态分配

如确实需要动态分配，必须：

1. 说明动态分配原因。
2. 明确分配和释放责任。
3. 明确最大内存占用。
4. 提供分配失败处理。
5. 避免在 ISR 中分配和释放内存。

### 12.3 缓冲区管理

所有缓冲区应明确：

- 容量。
- 数据单位。
- 所有权。
- 读写规则。
- 并发访问限制。

---

## 13. 代码风格规范

### 13.1 命名

- 文件：小写下划线。
- 函数：模块前缀 + 小写下划线。
- 类型：模块前缀 + `_t`。
- 宏：大写下划线。
- 私有变量：模块内部使用统一前缀或静态作用域。

### 13.2 头文件保护

```c
#ifndef MOTOR_H
#define MOTOR_H

/* Public declarations */

#endif
```

### 13.3 头文件依赖

公共头文件只包含必要依赖。

禁止在公共头文件中包含 MCU 厂商 HAL 或 RTOS 原生头文件，除非该头文件本身属于对应的 Platform 或 OS 适配实现。

### 13.4 函数实现

函数应尽量保持单一职责。

避免过长函数和复杂嵌套。

所有对外 API 必须具有必要的参数和返回值检查。

### 13.5 注释

公共 API 注释至少应说明：

- 功能。
- 参数。
- 返回值。
- 单位。
- 调用上下文。
- 阻塞行为。
- 并发约束。

---

## 14. 模块文档规范

每个模块必须提供 README.md。

推荐内容：

```markdown
# Module Name

## 1. Overview

## 2. Features

## 3. Architecture

## 4. Dependencies

## 5. Configuration

## 6. Public API

## 7. Initialization

## 8. Execution Context

## 9. Memory Usage

## 10. Platform Support

## 11. Examples

## 12. Limitations

## 13. Tests
```

README 应反映模块真实实现状态，不得将计划支持的平台描述为已经支持。

---

## 15. 测试规范

### 15.1 单元测试

模块应测试：

- 正常输入。
- 异常输入。
- 边界值。
- 状态转换。
- 超时处理。
- 资源不足。
- 错误恢复。

### 15.2 Mock

存在外部依赖的模块应支持通过 Mock 替换外部接口。

例如 Motor 模块可以通过模拟 Encoder 和驱动接口，在 PC 上测试控制逻辑。

### 15.3 集成测试

涉及多个模块协作时，应验证：

- 接口兼容性。
- 初始化顺序。
- 数据传递。
- 错误传播。
- 并发和时序行为。

---

## 16. 模块交付要求

一个模块达到可复用状态时，至少应提供：

| 项目           | 要求               |
| -------------- | ------------------ |
| 公共头文件     | 必须               |
| 源代码         | 必须               |
| CMakeLists.txt | 必须               |
| README.md      | 必须               |
| 依赖说明       | 必须               |
| 配置说明       | 如有配置则必须     |
| Port 定义      | 存在外部依赖时必须 |
| 单元测试       | 应提供             |
| 使用示例       | 应提供             |

---

## 17. 模块开发检查表

### 设计阶段

- [ ] 功能职责明确。
- [ ] 模块边界明确。
- [ ] 公共 API 已定义。
- [ ] 外部依赖已识别。
- [ ] 是否需要 Port 已确定。
- [ ] 是否依赖 OS 已确定。
- [ ] 内存策略已确定。

### 开发阶段

- [ ] 目录符合规范。
- [ ] 公共接口与内部实现分离。
- [ ] 不包含具体 MCU 依赖。
- [ ] 不直接依赖 RTOS 原生 API。
- [ ] 错误码符合规范。
- [ ] ISR 和任务上下文已明确。
- [ ] CMake 可以独立构建。

### 验证阶段

- [ ] Host PC 编译通过（适用时）。
- [ ] 单元测试通过。
- [ ] 外部依赖可以 Mock。
- [ ] 目标 MCU 验证通过。
- [ ] 裸机/RTOS 适用性已经验证。
- [ ] README 完整。

---

## 18. 总结

模块是框架软件能力的基本组成单元。

模块应当具有明确的功能职责、稳定的公共 API、独立的内部实现和清晰的外部依赖。

**模块负责提供能力，Port 负责定义外部依赖，Platform 负责提供具体实现。**

模块不应与特定 MCU、RTOS 或产品业务绑定。
