
# Embedded Software Framework

# Framework Architecture Specification

| 属性         | 内容                                 |
| ------------ | ------------------------------------ |
| Document     | Framework Architecture Specification |
| Version      | 1.0                                  |
| Status       | Draft                                |
| Language     | C99                                  |
| Runtime      | Bare-metal / RTOS                    |
| Build System | CMake                                |

---

## 1. 文档目的

本文档定义 Embedded Software Framework 的总体软件架构、分层结构、模块分类、依赖关系以及运行环境适配原则。

框架旨在构建一套跨 MCU、跨项目、跨运行环境的通用嵌入式软件基础设施。

通过将通用软件能力抽象为独立模块，使不同产品能够按需选择和组合模块，减少重复开发，提高软件复用率和可维护性。

### 1.1 设计目标

框架应满足以下目标：

1. **跨项目复用**：通用软件模块能够在不同产品项目之间复用。
2. **跨平台移植**：上层软件不依赖具体 MCU 厂商库和硬件实现。
3. **运行环境兼容**：支持裸机和 RTOS 两种运行环境。
4. **模块独立性**：模块具有明确的功能边界、公共接口和内部实现。
5. **按需集成**：项目能够选择性引入模块，不需要编译整个框架。
6. **资源可控**：适用于资源受限的嵌入式 MCU，避免不必要的动态内存和运行时开销。
7. **可测试性**：通用软件模块能够在 Host PC 环境下进行独立测试。

### 1.2 非设计目标

本框架不以实现完整 AUTOSAR 标准为目标。

不强制采用复杂的对象模型、自动注册机制、运行时服务发现或完整的软件组件运行环境。

框架优先保证模块边界清晰、接口稳定和实现简单。

---

## 2. 总体架构

框架采用分层架构与模块化设计相结合的方式。

### 2.1 架构分层

系统划分为以下五个逻辑层：

| 层级 | 名称                  | 主要职责                     |
| ---- | --------------------- | ---------------------------- |
| L5   | Application           | 产品业务逻辑                 |
| L4   | Components & Services | 可复用功能组件和系统服务     |
| L3   | Middleware & Runtime  | 协议栈、软件机制和运行时支持 |
| L2   | Core & HAL Interface  | 基础能力、硬件接口和 OS 接口 |
| L1   | Platform & BSP        | MCU、硬件和运行环境适配      |

#### 2.1.1 Application Layer

应用层负责具体产品的业务逻辑。

主要内容：

- 产品业务状态机。
- 产品功能组合。
- 产品任务规划。
- 业务数据管理。
- 产品级故障处理。
- 产品配置。

应用层可以调用框架提供的公共模块，但不应直接访问其他模块的内部实现。

应用层不属于通用框架的核心代码范围。

#### 2.1.2 Components & Services Layer

该层提供具有完整功能边界的可复用软件能力。

Components 主要提供面向具体功能的组件，例如：

- Motor
- Encoder
- Display
- Modem
- Sensor
- Animation Manager

Services 主要提供跨业务的软件服务，例如：

- Logger
- Storage Manager
- OTA Manager
- Diagnostic Manager
- Watchdog Service

该层允许组合下层模块形成更完整的软件能力。

组件不得直接依赖具体 MCU 厂商库或 RTOS 原生 API。

#### 2.1.3 Middleware & Runtime Layer

该层提供通用协议和软件运行机制。

Middleware 示例：

- CAN TP
- UDS
- Modbus
- MQTT
- Protocol Parser

Runtime 示例：

- Event Manager
- Timer Manager
- OS Abstraction
- 通用消息处理机制

协议模块应独立于具体硬件实现，通过下层模块提供的公共接口完成通信。

#### 2.1.4 Core & HAL Interface Layer

该层提供整个框架的基础定义和统一接口。

Core 包括：

- 基础数据类型。
- 统一错误码（当前头文件为 `framework/include/ef_error.h`）。
- 版本定义。
- 断言机制。
- 通用配置定义。
- 基础宏定义。

HAL Interface 定义通用硬件访问接口，例如：

- GPIO
- UART
- SPI
- I2C
- CAN
- Flash
- PWM
- Timer

OS Interface 定义统一运行环境接口，例如：

- Task
- Mutex
- Semaphore
- Queue
- Time
- Critical Section

该层只定义接口和通用机制，不负责具体硬件或操作系统实现。

#### 2.1.5 Platform & BSP Layer

该层负责将框架接口映射到具体硬件平台和运行环境。

主要内容：

- MCU 厂商库适配。
- 外设驱动实现。
- 时钟配置。
- 启动文件。
- 中断配置。
- 链接脚本。
- RTOS 适配。
- 编译器和架构相关代码。

平台示例：

- STM32F1
- STM32F4
- STM32G0
- APM32F1
- APM32F4
- GD32

---

## 3. 模块分类

框架中的软件模块按照职责划分为五种类型。目录上分别对应 `modules/utils/`、
`modules/drivers/`、`modules/protocols/`、`modules/services/`、`modules/components/`；
中间件逻辑层对应 `protocols/` 目录。

### 3.1 Utils

提供与硬件和运行环境无关的通用算法、数据结构和工具函数。

示例：

- CRC
- RingBuffer
- FIFO
- LinkedList
- StateMachine
- Filter
- Math

设计要求：

- 原则上不依赖其他框架模块。
- 不直接访问硬件。
- 不直接依赖 RTOS。
- 应尽可能支持 Host PC 单元测试。

### 3.2 Drivers

提供统一的硬件设备访问能力。

示例：

- CAN
- UART
- GPIO
- SPI
- I2C
- Flash
- PWM
- Encoder Hardware Driver

设计要求：

- 公共 API 与具体 MCU 实现分离。
- 通过平台适配实现硬件访问。
- 不向上层暴露厂商库类型。
- 不默认创建 RTOS Task。

### 3.3 Middleware

提供通信协议、数据传输和通用软件机制。

示例：

- CAN TP
- UDS
- Modbus
- MQTT
- Protocol Parser

设计要求：

- 通过公共接口依赖底层模块。
- 协议处理逻辑与物理通信硬件分离。
- 支持非阻塞处理和事件驱动设计。
- 明确执行上下文及超时机制。

### 3.4 Services

提供系统级通用服务。

示例：

- Logger
- Storage Manager
- OTA Manager
- Diagnostic Manager
- Watchdog Service

设计要求：

- 不与单一产品业务绑定。
- 可以组合 Drivers 和 Middleware。
- 应提供明确的配置和生命周期管理接口。

### 3.5 Components

提供相对完整、可复用的功能组件。

示例：

- Motor
- Display
- Modem
- Sensor
- Animation Manager

设计要求：

- 具有独立的功能职责。
- 对外提供稳定的公共 API。
- 内部实现不向其他模块暴露。
- 不与具体产品应用逻辑绑定。

---

## 4. 模块架构原则

### 4.1 Module + Port

框架采用 Module + Port 的设计思想。

Module 负责实现模块本身的功能。

Port 负责隔离模块对外部资源、硬件或平台能力的依赖。

并非所有模块都必须包含 Port。

纯算法模块无需 Port；存在硬件、操作系统或其他外部实现依赖时，才定义相应接口。

### 4.2 三种模块组织形式

#### 形式一：纯软件模块

适用于不依赖外部资源的模块。

例如：

```text
crc/
├── include/
│   └── crc.h
└── core/
    └── crc.c
```

#### 形式二：Module + Port

适用于需要依赖外部能力的模块。

例如：

```text
can/
├── include/
│   └── can.h
├── core/
│   └── can.c
└── port/
    └── can_port.h
```

具体硬件实现由 Platform 提供。

#### 形式三：Module + Protocol + Port

适用于内部功能复杂、需要拆分协议处理逻辑的模块。

例如：

```text
can_tp/
├── include/
│   └── can_tp.h
├── core/
│   ├── can_tp.c
│   ├── can_tp_tx.c
│   └── can_tp_rx.c
└── port/
    └── can_tp_port.h
```

Protocol 是模块内部的功能实现划分，不意味着必须建立独立的架构层。

### 4.3 接口隔离

模块之间只能通过公开 API 进行交互。

禁止：

- 直接访问其他模块的内部变量。
- 包含其他模块的私有头文件。
- 直接调用 MCU 厂商库。
- 将 RTOS 原生类型暴露到通用模块公共接口。
- 通过共享内部结构体实现隐式通信。

### 4.4 依赖方向

模块依赖必须保持明确和可追踪。

基本规则：

1. 上层模块可以依赖下层模块。
2. 下层模块不得依赖上层模块。
3. 同层模块之间可以存在经过定义的依赖，但应避免循环依赖。
4. Platform 可以实现 Core、HAL 和 OS Interface 定义的接口。
5. 通用模块不得直接依赖具体 Platform。
6. Application 可以组合框架模块，但不得修改模块内部实现来完成业务需求。

---

## 5. 硬件抽象设计

### 5.1 HAL Interface

HAL Interface 定义硬件访问的统一契约。

例如 UART：

```c
typedef struct
{
    int (*init)(void);
    int (*send)(const uint8_t *data, uint32_t length);
    int (*receive)(uint8_t *data, uint32_t length);
} hal_uart_ops_t;
```

具体平台负责实现相应接口。

### 5.2 Platform Implementation

平台实现必须满足对应 HAL Interface 的行为约定。

例如：

```text
platform/
├── mcu/
│   ├── stm32/
│   │   ├── stm32f1/
│   │   └── stm32f4/
│   └── apm32/
│       ├── apm32f1/
│       └── apm32f4/
└── os/                  运行环境适配，见 6.2
```

不同 MCU 的实现可以使用各自厂商库，但不得改变上层公共 API 的语义。

### 5.3 硬件能力差异

不同平台可能不支持相同的硬件能力。

框架应明确区分：

- 必须支持的基础能力。
- 可选能力。
- 平台特有能力。

对于不支持的能力，应返回统一的 `EF_ERR_NOT_SUPPORT`，不得通过空函数或伪造成功状态掩盖能力差异。

---

## 6. 运行环境抽象

### 6.1 支持的运行环境

框架第一阶段支持：

- Bare-metal
- FreeRTOS

后续可以扩展其他 RTOS。

### 6.2 OS Abstraction

通过统一 OS API 隔离运行环境差异。接口头文件位于 `framework/include/os/`，运行环境实现由
`platform/os/<runtime>/` 提供。

主要接口：

- Task
- Mutex
- Semaphore
- Queue
- Time
- Critical Section

不同运行环境按自身能力实现这些接口，不要求具有相同的调度模型。支持任务调度的运行环境实现
Task；裸机不提供任务调度，任务创建 API 返回不支持。

### 6.3 裸机运行模式

裸机环境不提供任务调度，也不实现任务创建；OSAL 的 `os_task_create()` 返回不支持。

需要周期执行的模块应提供非阻塞处理接口。

例如：

```c
void motor_process(void);
void can_process(void);
void modem_process(void);
```

由 Application 主循环或定时调度机制调用。

### 6.4 RTOS 运行模式

RTOS 环境由 Application / Runtime Integration 决定任务划分、优先级和执行周期。

模块不创建任务，也不提供内建任务循环或任务入口。需要周期推进的模块只提供 `process` /
`scan` / `update` 等单步入口，由应用在任务或主循环中调用。

应用任务由 Runtime Integration 创建；这是 RTOS 侧的实现选择，不是跨运行环境的业务契约。
跨运行环境复用的业务逻辑不得依赖任务创建，也不应假设调用方一定是任务。

### 6.5 执行上下文

模块接口必须明确支持的执行上下文：

- ISR Context
- Task Context
- Main Loop Context

禁止在 ISR 中调用可能阻塞的接口。

---

## 7. 内存管理原则

框架默认采用静态内存分配。

设计要求：

1. 优先使用静态对象和调用方提供的缓冲区。
2. 不得默认依赖 malloc/free。
3. 对动态内存使用必须明确说明容量、所有权和释放责任。
4. 缓冲区大小应可配置。
5. 不允许未经说明的隐式内存分配。
6. 对固定容量资源应提供明确的资源不足错误码。

---

## 8. 时间与调度原则

框架提供统一时间接口。

例如：

```c
uint32_t ef_time_get_ms(void);
```

时间接口应具有统一的毫秒单位和明确的计数溢出语义。

所有周期执行逻辑应与具体调度机制分离。

模块应区分：

- 初始化接口。
- 功能控制接口。
- 周期处理接口。
- 事件处理接口。

周期处理函数应尽可能非阻塞。

---

## 9. 模块生命周期

框架不强制所有模块采用统一的自动生命周期管理器。

默认采用显式生命周期：

```text
UNINITIALIZED
      |
      v
INITIALIZED
      |
      v
RUNNING
      |
      v
STOPPED
```

具体模块可以根据自身职责定义不同状态。

模块应明确：

- 初始化条件。
- 初始化顺序。
- 启动条件。
- 停止条件。
- 重复调用行为。
- 错误恢复行为。

模块之间的初始化顺序由 Application 或系统初始化代码明确管理。

---

## 10. 测试架构

框架采用分层测试策略。

### 10.1 Unit Test

在 Host PC 上测试纯软件模块和不依赖真实硬件的模块逻辑。

### 10.2 Integration Test

验证多个模块之间的接口和协作关系。

### 10.3 Platform Test

在真实 MCU 上验证 HAL、Port、驱动和运行环境适配。

### 10.4 Cross-Platform Test

同一模块至少应在两个不同运行环境或硬件平台上进行适用性验证，才能认定其具有相应的跨平台能力。

---

## 11. 架构约束

所有框架模块必须遵守：

1. 使用 C99 标准。
2. 公共 API 不依赖 MCU 厂商头文件。
3. 公共 API 不依赖 RTOS 原生类型。
4. 模块之间不得循环依赖。
5. 模块必须有明确的功能边界。
6. 模块必须提供独立的构建定义。
7. 模块配置必须有明确的默认值。
8. 模块应提供必要的 README 和测试。
9. 不允许为了追求抽象而引入不必要的运行时机制。
10. 不允许未经评估地增加跨模块隐式依赖。

---

## 12. 架构演进

第一阶段：

- STM32 平台。
- Bare-metal。
- FreeRTOS。
- CMake。
- 基础 Utils、Drivers 和 Services。

第二阶段：

- APM32、GD32 等平台。
- 完善 Middleware。
- 完善 Components。
- 增加 Host 测试。
- 增加模块依赖检查。

第三阶段：

- 独立模块版本管理。
- 自动化测试。
- 模块包管理。
- 更多 RTOS 和编译器支持。

---

## 13. 总结

本框架采用分层架构和模块化设计。

核心设计思想：

**模块负责实现独立的软件能力，Port 负责隔离外部依赖，Platform 负责适配具体硬件和运行环境，Application 负责组合模块完成产品功能。**

框架优先保证模块的独立性、接口稳定性、资源可控性和跨项目复用能力。
