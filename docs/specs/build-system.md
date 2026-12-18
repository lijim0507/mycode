# Embedded Software Framework

# Build System Specification

| 属性                  | 内容                       |
| --------------------- | -------------------------- |
| Document              | Build System Specification |
| Version               | 1.0                        |
| Status                | Draft                      |
| Build System          | CMake                      |
| Minimum CMake Version | 3.20                       |
| Language              | C99                        |
| Compiler              | GCC / ARM GCC / Clang      |

---

## 1. 文档目的

本文档定义 Embedded Software Framework 的构建系统架构、模块注册方式、依赖管理、平台选择、运行环境选择和项目集成方式。

构建系统应实现：

1. 模块独立构建。
2. 模块按需启用。
3. 模块依赖管理。
4. MCU 平台选择。
5. 运行环境选择。
6. 编译选项统一管理。
7. Host PC 单元测试。
8. 独立项目集成。

---

## 2. 构建系统设计原则

### 2.1 模块独立性

每个模块应具有独立的 CMakeLists.txt。

模块只管理自身的源文件、公共头文件和直接依赖。

根目录负责组织模块，不应集中维护所有模块的源文件列表。

### 2.2 Target 化管理

使用 CMake Target 管理模块。

每个模块对应一个独立 Target。

例如：

```text
ef_core
ef_utils_crc
ef_driver_can
ef_middleware_can_tp
ef_middleware_uds
ef_component_motor
```

模块依赖通过：

```cmake
target_link_libraries()
```

进行声明。

禁止通过全局变量维护所有模块的源文件和依赖关系。

### 2.3 按需编译

框架通过配置选项决定模块是否参与构建。

未启用的模块不应被加入构建目标。

### 2.4 平台隔离

通用模块不负责选择 MCU。

平台选择由项目或框架顶层配置完成。

### 2.5 构建配置独立

不同 MCU、RTOS 和编译配置应使用独立的 CMake Build Directory。

不应在同一个 Build Directory 中随意切换不同工具链。

---

## 3. 仓库目录结构

构建系统按照以下目录组织：

```text
embedded-framework/
│
├── CMakeLists.txt
│
├── cmake/
│   ├── framework_options.cmake
│   ├── framework_modules.cmake
│   ├── framework_platform.cmake
│   ├── framework_compiler.cmake
│   │
│   └── toolchain/
│       ├── arm-none-eabi-gcc.cmake
│       └── host-gcc.cmake
│
├── config/
│
├── core/
│   └── CMakeLists.txt
│
├── utils/
│   ├── crc/
│   │   └── CMakeLists.txt
│   └── ringbuffer/
│       └── CMakeLists.txt
│
├── drivers/
│   ├── can/
│   │   └── CMakeLists.txt
│   └── flash/
│       └── CMakeLists.txt
│
├── middleware/
│   ├── can_tp/
│   │   └── CMakeLists.txt
│   └── uds/
│       └── CMakeLists.txt
│
├── components/
│   └── motor/
│       └── CMakeLists.txt
│
├── ports/
│   ├── baremetal/
│   │   └── CMakeLists.txt
│   ├── freertos/
│   │   └── CMakeLists.txt
│   └── host/
│       └── CMakeLists.txt
│
├── platform/
│   └── mcu/
│       ├── stm32/
│       │   ├── common/
│       │   ├── stm32f1/
│       │   └── stm32f4/
│       └── apm32/
│
├── tests/
│
└── examples/
```

每个模块负责自己的构建规则。

根目录只负责：

- 加载构建配置。
- 初始化基础 Target。
- 选择 Platform。
- 选择 OS。
- 启用模块。
- 检查依赖关系。

---

## 4. CMake Target 设计

### 4.1 Target 命名

统一采用：

```text
ef_<module_name>
```

例如：

```cmake
ef_core
ef_utils_crc
ef_utils_ringbuffer
ef_driver_can
ef_driver_flash
ef_middleware_can_tp
ef_middleware_uds
ef_component_motor
ef_os
ef_platform_stm32f4
```

### 4.2 Alias Target

建议为公共模块创建命名空间别名。

例如：

```cmake
add_library(ef_core STATIC
    src/ef_error.c
)

add_library(ef::core ALIAS ef_core)
```

其他模块可以使用：

```cmake
target_link_libraries(ef_driver_can
    PUBLIC ef::core
)
```

这样可以避免 Target 名称混乱。

### 4.3 Target 类型

默认采用：

```cmake
add_library(module STATIC ...)
```

即静态库。

对于纯算法模块和通用模块，优先使用静态库。

如果后续需要支持特殊编译场景，可以再增加 INTERFACE Target 或 OBJECT Target。

---

## 5. 全局配置设计

### 5.1 配置入口

通过 CMake Cache Variable 配置框架。

建议配置项：

```cmake
EF_PLATFORM
EF_OS
EF_ENABLE_CAN
EF_ENABLE_FLASH
EF_ENABLE_CAN_TP
EF_ENABLE_UDS
EF_ENABLE_MOTOR
EF_BUILD_TESTS
EF_BUILD_EXAMPLES
```

### 5.2 平台配置

第一阶段支持：

```text
EF_PLATFORM:
    stm32f1
    stm32f4
    host
```

后续扩展：

```text
apm32f1
apm32f4
gd32f3
```

### 5.3 运行环境配置

```text
EF_OS:
    baremetal
    freertos
    host
```

其中 host 主要用于 PC 测试，不代表所有 MCU 运行功能都可以在 PC 上实现。

### 5.4 配置约束

1. 平台只能选择一个。
2. 运行环境只能选择一个。
3. 不允许同时启用互相冲突的平台实现。
4. 模块依赖必须经过检查。
5. 配置错误应在 CMake 配置阶段报告。

---

## 6. 根目录 CMakeLists.txt

根目录负责组织整个框架。

示例：

```cmake
cmake_minimum_required(VERSION 3.20)

project(EmbeddedFramework
    VERSION 1.0.0
    LANGUAGES C
)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

list(APPEND CMAKE_MODULE_PATH
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake"
)

include(framework_options)

# Core
add_subdirectory(core)

# OS Abstraction
add_subdirectory(ports/${EF_OS})

# Platform
include(framework_platform)

# Utils
add_subdirectory(utils/crc)
add_subdirectory(utils/ringbuffer)

# Drivers
if(EF_ENABLE_CAN)
    add_subdirectory(drivers/can)
endif()

if(EF_ENABLE_FLASH)
    add_subdirectory(drivers/flash)
endif()

# Middleware
if(EF_ENABLE_CAN_TP)
    add_subdirectory(middleware/can_tp)
endif()

if(EF_ENABLE_UDS)
    add_subdirectory(middleware/uds)
endif()

# Components
if(EF_ENABLE_MOTOR)
    add_subdirectory(components/motor)
endif()

# Tests
if(EF_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
```

说明：

上述为第一版示例。

实际工程中，Platform、OS 和第三方依赖应在模块加入之前完成初始化。

如果平台适配依赖厂商 SDK，应先配置 SDK 和平台 Target，再构建相关 Driver。

---

## 7. 配置选项管理

建议将配置统一放在：

```text
cmake/framework_options.cmake
```

示例：

```cmake
set(EF_PLATFORM "stm32f4"
    CACHE STRING "Target platform"
)

set(EF_OS "freertos"
    CACHE STRING "Runtime environment"
)

set_property(CACHE EF_OS PROPERTY STRINGS
    baremetal freertos host
)

option(EF_ENABLE_CAN
    "Enable CAN driver" ON
)

option(EF_ENABLE_FLASH
    "Enable Flash driver" ON
)

option(EF_ENABLE_CAN_TP
    "Enable CAN TP middleware" OFF
)

option(EF_ENABLE_UDS
    "Enable UDS middleware" OFF
)

option(EF_ENABLE_MOTOR
    "Enable Motor component" OFF
)

option(EF_BUILD_TESTS
    "Build unit tests" OFF
)

option(EF_BUILD_EXAMPLES
    "Build examples" OFF
)
```

建议对配置值进行合法性检查：

```cmake
set(EF_VALID_OS
    baremetal
    freertos
    host
)

if(NOT EF_OS IN_LIST EF_VALID_OS)
    message(FATAL_ERROR
        "Unsupported EF_OS: ${EF_OS}"
    )
endif()
```

---

## 8. 模块构建规范

每个模块应独立定义自己的构建规则。

### 8.1 Core 模块

```cmake
add_library(ef_core STATIC
    src/ef_error.c
)

target_include_directories(ef_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

add_library(ef::core ALIAS ef_core)
```

### 8.2 CRC 模块

```cmake
add_library(ef_utils_crc STATIC
    src/crc.c
)

target_include_directories(ef_utils_crc
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

add_library(ef::utils_crc ALIAS ef_utils_crc)
```

CRC 不依赖 OS、HAL 或 MCU 平台。

因此不应该为它添加这些依赖。

### 8.3 CAN 模块

```cmake
add_library(ef_driver_can STATIC
    src/can.c
)

target_include_directories(ef_driver_can
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include

    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(ef_driver_can
    PUBLIC
        ef::core
)

add_library(ef::driver_can ALIAS ef_driver_can)
```

具体 CAN Port 实现由 Platform 提供。

CAN Driver 的通用实现不得直接链接某个 MCU 厂商 HAL 库。

### 8.4 Motor 模块

```cmake
add_library(ef_component_motor STATIC
    src/motor.c
)

target_include_directories(ef_component_motor
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(ef_component_motor
    PUBLIC
        ef::core
        ef::driver_encoder
)

add_library(ef::component_motor ALIAS
    ef_component_motor
)
```

如果 Motor 实际依赖的是抽象 Encoder 接口，而非某个具体 Encoder Driver，应将依赖关系定义为接口 Target。

---

## 9. 模块依赖管理

### 9.1 依赖声明

每个模块必须显式声明自己的直接依赖。

例如：

```text
UDS
 |
 v
CAN TP
 |
 v
CAN
 |
 v
Platform CAN
```

### 9.2 依赖检查

如果启用了 UDS，则必须满足 CAN TP 已经可用。

例如：

```cmake
if(EF_ENABLE_UDS AND NOT EF_ENABLE_CAN_TP)
    message(FATAL_ERROR
        "UDS requires CAN TP"
    )
endif()
```

CAN TP 如果采用 CAN Driver 作为传输接口，也需要检查相应依赖。

### 9.3 传递依赖

使用 CMake Target 管理传递依赖。

例如：

```cmake
target_link_libraries(ef_middleware_uds
    PUBLIC
        ef::middleware_can_tp
)
```

如果 UDS 的公共头文件使用了 CAN TP 的公共类型，则应采用 PUBLIC 依赖。

如果仅在 UDS 内部实现中使用，则应采用 PRIVATE 依赖。

### 9.4 循环依赖

禁止模块之间出现循环依赖。

循环依赖必须通过重新划分职责、引入接口 Target 或调整上层组合关系解决。

---

## 10. Platform 构建设计

### 10.1 Platform Target

每个具体平台应提供独立 Target。

例如：

```cmake
add_library(ef_platform_stm32f4 STATIC
    startup/startup_stm32f4xx.s
    system/system_stm32f4xx.c
    drivers/can/can_port_stm32f4.c
    drivers/flash/flash_port_stm32f4.c
)
```

平台 Target 负责：

- MCU 厂商库。
- 芯片型号宏定义。
- 启动文件。
- 时钟配置。
- 外设适配。
- 编译器相关选项。
- 必要的链接脚本配置。

### 10.2 平台选择

平台只能由顶层配置选择。

例如：

```cmake
if(EF_PLATFORM STREQUAL "stm32f4")
    add_subdirectory(platform/mcu/stm32/stm32f4)
elseif(EF_PLATFORM STREQUAL "stm32f1")
    add_subdirectory(platform/mcu/stm32/stm32f1)
else()
    message(FATAL_ERROR
        "Unsupported platform: ${EF_PLATFORM}"
    )
endif()
```

### 10.3 HAL 厂商库

厂商 HAL 库应作为 Platform 的内部依赖。

不应将厂商 HAL 头文件目录无条件暴露给所有框架模块。

只有实际需要厂商 HAL 的平台实现文件才应访问相关头文件。

---

## 11. OS Port 构建设计

不同运行环境提供不同的 OS 实现。

目录：

```text
ports/
├── baremetal/
├── freertos/
└── host/
```

### 11.1 Bare-metal

```cmake
add_library(ef_os_baremetal STATIC
    os_task.c
    os_time.c
    os_critical.c
)

target_include_directories(ef_os_baremetal
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

add_library(ef::os ALIAS ef_os_baremetal)
```

裸机不支持的功能应有明确的能力定义。

例如，如果裸机配置没有提供动态任务创建能力，则相关 API 应返回不支持，或者通过编译期配置排除。

### 11.2 FreeRTOS

```cmake
add_library(ef_os_freertos STATIC
    os_task.c
    os_mutex.c
    os_sem.c
    os_queue.c
    os_time.c
)

target_include_directories(ef_os_freertos
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(ef_os_freertos
    PRIVATE
        freertos_kernel
)

add_library(ef::os ALIAS ef_os_freertos)
```

FreeRTOS Kernel 本身作为外部依赖提供。

### 11.3 统一接口

不同 OS 实现必须提供相同的公共接口。

模块不得直接根据 `EF_OS` 判断并调用 FreeRTOS 原生 API。

---

## 12. 编译配置管理

### 12.1 通用编译选项

框架应统一 C 标准、警告和必要的编译定义。

例如：

```cmake
add_library(ef_build_options INTERFACE)

target_compile_features(ef_build_options
    INTERFACE
        c_std_99
)

target_compile_options(ef_build_options
    INTERFACE
        -Wall
        -Wextra
)
```

框架模块可以通过：

```cmake
target_link_libraries(ef_core
    PRIVATE ef_build_options
)
```

使用统一编译选项。

### 12.2 平台编译选项

以下内容由具体 Platform 管理：

- CPU 架构选项。
- FPU 配置。
- ABI 配置。
- 芯片型号宏。
- 优化等级。
- 启动文件。
- 链接脚本。

不要把 `-mcpu`、`-mfpu` 等具体 CPU 选项写入通用模块。

### 12.3 Debug 和 Release

建议通过标准 CMake Build Type 管理：

```text
Debug
Release
RelWithDebInfo
MinSizeRel
```

不同配置应采用不同优化和调试策略。

---

## 13. 配置头文件生成

可以使用 CMake configure_file() 生成框架配置头文件。

例如：

```c
/* ef_config.h.in */

#cmakedefine01 EF_ENABLE_CAN
#cmakedefine01 EF_ENABLE_FLASH
#cmakedefine01 EF_ENABLE_UDS
#cmakedefine01 EF_ENABLE_MOTOR
```

CMake：

```cmake
configure_file(
    config/ef_config.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/ef_config.h
)
```

将生成目录加入公共头文件搜索路径：

```cmake
target_include_directories(ef_core
    PUBLIC
        ${CMAKE_CURRENT_BINARY_DIR}/generated
)
```

生成配置应由构建系统管理，不建议直接修改生成文件。

模块内部如有特殊配置，应优先使用独立配置文件或 Target Compile Definitions。

---

## 14. Host PC 测试构建

框架应支持 Host PC 构建。

主要用途：

- 纯算法模块测试。
- 数据结构测试。
- 协议解析测试。
- 状态机测试。
- Mock 驱动测试。

建议使用 CTest 管理测试。

例如：

```cmake
enable_testing()

add_executable(test_crc
    test_crc.c
)

target_link_libraries(test_crc
    PRIVATE
        ef::utils_crc
)

add_test(
    NAME crc_test
    COMMAND test_crc
)
```

Host 构建不应强制引入 MCU 启动文件、链接脚本和外设库。

---

## 15. 工具链配置

### 15.1 ARM GCC

建议提供独立工具链文件：

```text
cmake/toolchain/arm-none-eabi-gcc.cmake
```

示例：

```cmake
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(CMAKE_C_COMPILER arm-none-eabi-gcc)
set(CMAKE_ASM_COMPILER arm-none-eabi-gcc)

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
```

具体 CPU 参数由 Platform 配置。

### 15.2 Host GCC

Host PC 默认使用系统编译器。

也可以提供独立的 Host Toolchain 文件，以便统一自动化测试环境。

### 15.3 工具链切换

CMake Toolchain 应在第一次配置时指定。

切换编译器、目标架构或工具链时，应使用新的 Build Directory。

---

## 16. 项目集成方式

框架初期采用 Monorepo 和 add_subdirectory 集成。

产品项目目录：

```text
motor_project/
├── CMakeLists.txt
├── application/
├── platform/
├── config/
└── linker/
```

项目通过：

```cmake
add_subdirectory(
    path/to/embedded-framework
    embedded-framework
)
```

引入框架。

项目负责：

- 选择 MCU。
- 选择 OS。
- 配置模块。
- 提供产品应用代码。
- 提供必要的平台配置。
- 定义最终可执行文件。

框架负责：

- 模块实现。
- 模块依赖。
- 公共接口。
- 通用构建规则。

---

## 17. 构建命令

### 17.1 STM32F4 + FreeRTOS

```bash
cmake -S . -B build/stm32f4-freertos \
    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain/arm-none-eabi-gcc.cmake \
    -DEF_PLATFORM=stm32f4 \
    -DEF_OS=freertos \
    -DEF_ENABLE_CAN=ON \
    -DEF_ENABLE_FLASH=ON \
    -DEF_ENABLE_CAN_TP=ON \
    -DEF_ENABLE_UDS=ON \
    -DEF_ENABLE_MOTOR=ON \
    -DEF_BUILD_TESTS=OFF

cmake --build build/stm32f4-freertos
```

### 17.2 STM32F4 + Bare-metal

```bash
cmake -S . -B build/stm32f4-baremetal \
    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain/arm-none-eabi-gcc.cmake \
    -DEF_PLATFORM=stm32f4 \
    -DEF_OS=baremetal \
    -DEF_ENABLE_CAN=ON \
    -DEF_ENABLE_FLASH=ON

cmake --build build/stm32f4-baremetal
```

### 17.3 Host PC

```bash
cmake -S . -B build/host \
    -DEF_PLATFORM=host \
    -DEF_OS=host \
    -DEF_BUILD_TESTS=ON

cmake --build build/host

ctest --test-dir build/host --output-on-failure
```

---

## 18. 构建检查要求

构建系统应满足以下要求：

### 18.1 模块独立性

- 每个模块具有独立 CMakeLists.txt。
- 模块仅声明自身源文件。
- 模块依赖通过 Target 管理。
- 未启用模块不进入构建。

### 18.2 依赖完整性

- 模块依赖必须明确。
- 不允许循环依赖。
- 缺失依赖应在配置阶段报告。
- 不允许通过全局源文件列表隐式引入依赖。

### 18.3 平台隔离

- 不同 MCU 使用不同 Platform Target。
- 通用模块不包含厂商头文件。
- 不同运行环境使用不同 OS 实现。
- 平台特定编译选项不得污染通用模块。

### 18.4 测试能力

- 支持 Host PC 构建。
- 支持 CTest。
- 支持 Mock。
- 支持不同平台独立构建。

---

## 19. 后续扩展规划

第一阶段：

- CMake。
- Monorepo。
- 静态库 Target。
- 基础配置选项。
- 显式模块依赖。
- STM32 + Bare-metal / FreeRTOS。
- Host PC 测试。

第二阶段：

- 模块自动依赖检查。
- 统一配置生成。
- 更多 MCU 平台。
- 第三方库管理。
- CI 自动化构建。

第三阶段：

- 独立模块版本管理。
- CMake FetchContent 或其他模块分发机制。
- 模块包管理。
- Kconfig 配置系统。
- 多工具链和多编译器支持。

---

## 20. 总结

本框架采用 CMake Target 化构建方式。

每个模块负责自己的构建规则，框架根目录负责组织模块、平台和运行环境。

构建系统的核心原则：

**模块独立定义，依赖显式声明，平台统一选择，运行环境独立适配，项目按需组合。**

构建系统不应成为模块之间的隐式耦合来

# 构建系统规范

> 文档状态：目标构建系统设计（v0.1），尚未在仓库中实现。
>
> 关联文档：[框架架构规范](../architecture/framework-architecture.md)、[模块开发规范](module-development.md)。
>
> 本文描述目标 CMake 工程。当前仓库根 `CMakeLists.txt` 仍是 ESP-IDF demo 入口，ESP32 模块由 demo 清单接入，STM32F1 demo 使用 Keil；这些都不是目标构建系统的实现。

## 1. 目标与约束

构建系统的目标是让项目能够：

- 只编译和链接实际选择的模块；
- 通过目标依赖准确表达模块之间的依赖；
- 分别选择 MCU 平台和运行环境；
- 在没有目标板和目标工具链的情况下构建主机单元测试；
- 在 ESP32、STM32 等平台之间迁移时，只替换平台适配和 port，而不是改动模块核心；
- 通过配置发现缺失依赖、错误的平台/运行环境和不受支持的组合。

基本约束：

- CMake 最低版本为 3.20。
- 框架源码使用 C99；框架不要求 C++ 工具链，不引入 C++ 运行时。
- 构建采用目标（target）组织，不使用全局 include 路径、全局宏或把所有源文件放进一个大静态库。
- 选择是显式的。项目添加哪些模块、向最终目标链接哪些模块，就只构建这些能力。
- 第一版不引入 Kconfig、模块自动发现、自动注册、包管理器或 `FetchContent`。
- 框架不下载或内置 FreeRTOS 内核和芯片厂商 SDK；外部依赖由项目或平台集成层以 CMake 目标提供。
- 第一版不提供安装、导出和跨仓库包消费；模块和平台随 Monorepo 一起使用。

## 2. 构建目录与文件

目标结构：

```text
<framework-root>/
├── CMakeLists.txt                  # 框架入口，可被项目 add_subdirectory
├── cmake/
│   ├── framework.cmake             # 平台/运行环境选择与公共校验
│   ├── module.cmake                # 模块 common 约定、必要时辅助建目标
│   └── toolchain/
│       ├── arm-none-eabi-gcc.cmake
│       └── host-gcc.cmake
├── core/                           # 公共基础
├── hal/                            # HAL 接口
├── os/                             # OS API 接口
├── utils/                          # 纯软件模块
├── drivers/                        # 驱动模块
├── middleware/                     # 中间件模块
├── services/                       # 服务模块
├── components/                     # 组件模块
├── platform/mcu/<vendor>/<series>/     # MCU 平台实现
├── ports/<runtime>/                # OS 适配实现
├── tests/
│   └── host/CMakeLists.txt         # 主机测试入口
├── examples/                       # 示例工程
└── projects/<project>/CMakeLists.txt
```

约束：

- 每个模块有自己的 `CMakeLists.txt`。
- 每个平台适配包和运行环境适配包也有自己的 `CMakeLists.txt`。
- 顶层产品入口是 `projects/<project>/CMakeLists.txt` 或独立产品工程，不是“全部模块”的根入口。
- `tests/host/` 是独立的主机测试入口，不参与固件构建。
- 不在仓库根目录维护 `add_subdirectory()` 扫描所有模块的脚本。模块必须由项目显式加入。
- 模块源文件和平台源文件显式列出，不使用 `file(GLOB)` 发现源文件。
- 源文件、include 目录和依赖都由 CMake 目标表达；不使用全局 `include_directories()`、`add_definitions()`、`link_libraries()`。
- CMake 辅助文件只负责通用机制和目标约定，不包含具体产品选择。

## 3. 目标命名与角色

| 目标                       | 类型                               | 职责                                                     |
| -------------------------- | ---------------------------------- | -------------------------------------------------------- |
| `ef_core`                | 接口目标，含实现时可为静态库       | 基础类型、错误码、版本、统一时间接口声明和通用运行时接口 |
| `ef_hal`                 | 接口目标                           | HAL API 声明，不提供实现                                 |
| `ef_os`                  | 接口目标                           | OS API 声明，不提供实现                                  |
| `ef_<module>`            | 静态库；纯头文件模块可以是接口目标 | 模块公共 API、core 和选中的 port                         |
| `ef_platform_<platform>` | 静态库                             | 启动、时钟、链接脚本、HAL 实现和平台系统代码             |
| `ef_os_<runtime>`        | 静态库                             | OS API 在裸机、FreeRTOS、主机测试环境上的实现            |
| `test_<module>`          | 可执行目标                         | 主机单元测试，不是固件目标                               |
| 产品应用目标               | 可执行目标                         | 项目负责命名的最终固件，例如 `motor_app`               |

约束：

- 模块名在框架内必须唯一，模块目标统一命名为 `ef_<module>`，例如 `ef_can`、`ef_can_tp`、`ef_uds`。
- 每个平台和运行环境只对应一个适配目标；同一构建配置中不能同时链接两个平台目标或两个 OS 适配目标。
- 框架不提供把全部模块链接在一起的“大库”。最终链接由项目应用目标完成。
- `ef_core`、`ef_hal`、`ef_os` 以接口为主；若加入与运行环境无关的实现，可以拆为静态实现目标，但不能携带平台依赖。
- 目标名称是构建系统内的公共标识。增加模块、平台或 OS 适配时不能随意改名。

## 4. 依赖拓扑

```text
            产品应用 <app>
              │
   ┌──────────┼───────────────┐
   │          │               │
   v          v               v
ef_<module>  ef_<module>   ef_platform_<platform>   ef_os_<runtime>
   │             │                 │                     │
   │             ├─────────────────┘                     │
   │             │                                       │
   └─────────────┴───────────> ef_core / ef_hal / ef_os 接口目标
```

规则：

- 模块依赖另一个模块时，应声明到该模块目标的依赖，而不是声明其源文件或 include 目录。
- 模块的公共头直接包含下层模块公共头时使用 `PUBLIC` 依赖；仅实现使用的依赖使用 `PRIVATE`。
- 模块可以链接 `ef_core`、`ef_hal`、`ef_os` 接口；不得链接 `ef_platform_<platform>` 或具体的 `ef_os_<runtime>`。
- 平台目标实现 `ef_hal`，可链接厂商 SDK；不得链接模块、服务、组件或应用。
- OS 适配目标实现 `ef_os`，可链接外部 RTOS 目标和 HAL 接口；不得依赖模块、服务或应用。
- 使用 OS API 的产品应用目标负责链接所选模块、一个平台适配目标和一个运行环境适配目标；不依赖 OS 的极简目标不应被强制链接 OS 适配。
- 模块的 port 实现只能使用 HAL/OS 接口；平台差异由 `ef_platform_<platform>` 实现，不能把厂商 SDK 目标变成模块的公开依赖。
- 模块之间的依赖必须向下或同层，且不能形成环；CMake 目标依赖不允许出现反向依赖。
- 如果最终链接出现未定义符号，优先检查模块是否没有链接所需接口、平台/OS 是否缺少实现，而不是在模块里偷偷包含平台源文件。

## 5. 平台和运行环境选择

项目应在添加框架目录前设置：

```cmake
set(EF_PLATFORM "stm32f4" CACHE STRING "MCU platform")
set(EF_OS "freertos" CACHE STRING "Runtime")
```

框架入口据此：

- 添加对应平台适配目标 `ef_platform_<EF_PLATFORM>`；
- 添加对应运行环境适配目标 `ef_os_<EF_OS>`；
- 添加 `ef_core`、`ef_hal`、`ef_os`；
- 校验选择的平台/运行环境存在且只有一个。

| 变量               | 作用                 | 要求                                                            |
| ------------------ | -------------------- | --------------------------------------------------------------- |
| `EF_PLATFORM`    | 选择 MCU 平台适配    | 产品构建必须设置；主机测试使用 `host`                         |
| `EF_OS`          | 选择运行环境         | 产品构建为 `baremetal` 或 `freertos`；主机测试使用 `host` |
| `EF_BUILD_TESTS` | 是否添加主机测试目标 | 默认 `OFF`；只能在主机测试配置中开启                          |

约束：

- 一次 CMake 配置只选择一个平台和一个运行环境。需要同时验证裸机和 FreeRTOS 时使用两个构建目录，而不是在同一配置里混用两套适配。
- 同一构建配置可以有多个可执行目标（例如 bootloader 和 app），但它们必须面向同一平台；只有实际使用 OS API 的目标才链接 OS 适配目标。
- 不使用 `EF_ENABLE_CAN`、`EF_ENABLE_UDS` 这类全局模块开关控制编译。模块选择由项目显式添加并链接相应目标完成，避免全局选项组合爆炸。
- `EF_PLATFORM=host`、`EF_OS=host` 只用于主机测试。主机适配不能用来推断目标硬件的时序、中断或调度行为。
- 框架不内置 RTOS 内核。使用 FreeRTOS 时，项目或平台集成层必须提供包含 FreeRTOS 内核、MCU port、`FreeRTOSConfig.h` 和头文件路径的 CMake 目标；`ef_os_freertos` 以私有方式链接它。具体导入目标名称属于 OS 适配的构建契约，必须在该适配的 CMake 中明确声明，不能依赖全局 include 路径。
- 框架不要求各厂商 SDK 使用统一的 CMake 目标名；平台适配包负责以私有方式集成 SDK。厂商 SDK 不能被模块公开依赖。

## 6. 模块目标

### 6.1 模块 CMakeLists.txt

模块构建定义显式列出 core 源文件，选择当前平台需要编译的 `platform/` 下 port 实现，并声明公共
API 依赖。模块的 `port/` 只保留接口头：

```cmake
set(EF_CAN_SOURCES
    core/can.c
)

if(EF_PLATFORM STREQUAL "stm32f4")
    list(APPEND EF_CAN_SOURCES
        ${FRAMEWORK_ROOT}/platform/mcu/stm32/stm32f4/canif/stm32_can_port.c)
elseif(EF_PLATFORM STREQUAL "host")
    list(APPEND EF_CAN_SOURCES
        ${FRAMEWORK_ROOT}/platform/host/canif/host_can_port.c)
else()
    message(FATAL_ERROR "can: 未适配平台 ${EF_PLATFORM}")
endif()

add_library(ef_can STATIC ${EF_CAN_SOURCES})

target_include_directories(ef_can
    PUBLIC
        include
    PRIVATE
        core
        port
)

target_link_libraries(ef_can
    PRIVATE
        ef_core
        ef_hal
        ef_os
)
```

示例只说明组织方式，实际模块文件列表以模块目录为准。可见性按以下规则处理：

- 公共头所在的 `include/` 通常作为 `PUBLIC` include。
- `core/` 的内部头只能作为 `PRIVATE` include。
- `port/` 默认作为 `PRIVATE` include；只有公共 API 明确要求调用方提供某个 port 接口时，才把对应头暴露为公共契约。即使公开，也不能暴露厂商 SDK 头文件。
- 纯算法模块不应链接 `ef_hal` 或 `ef_os`；硬件模块应只在确实需要时链接它们。
- 模块需要使用下层模块公共 API 时，链接目标；不复制其源文件，不直接加入其 include 目录。
- 平台 port 源文件位于 `platform/`，按 `EF_PLATFORM` 选择；模块的 `port/` 只保留接口头。缺少目标平台 port 时必须配置失败，不能静默退回软件实现或厂商实现。
- 模块核心不能因为选择了 FreeRTOS 就包含 FreeRTOS 头文件；OS 适配由 `ef_os` 接口和最终链接的 `ef_os_<runtime>` 承担。
- 不把测试源文件、示例源文件加入生产模块目标。

### 6.2 依赖声明与校验

模块在 `CMakeLists.txt` 中声明必需依赖。依赖模块必须已经由项目先添加，缺少目标时应在配置阶段报错：

```cmake
if(NOT TARGET ef_can_tp)
    message(FATAL_ERROR "ef_uds 依赖 ef_can_tp，请先添加 can_tp 模块")
endif()

target_link_libraries(ef_uds
    PRIVATE
        ef_can_tp
        ef_core
)
```

规则：

- 依赖关系必须由 CMake 目标表达，不能依赖链接顺序或包含路径顺序。
- 项目必须先添加被依赖模块，再添加依赖它的模块。第一版不提供自动依赖闭包和自动 `add_subdirectory()`。
- 模块缺失、平台未适配、OS 适配缺失必须在配置阶段或明确的链接诊断中暴露；不能靠运行时返回 `NULL` 来掩盖构建配置错误。
- 后续可以增加可选的模块依赖解析辅助，但必须保留“模块目标及其公共依赖是唯一事实来源”的规则，不能把依赖关系复制到一份长期漂移的中央清单中。
- 新增模块时，不能为了让某个应用的源码能编译，就把它直接加入应用目标的源文件列表。

### 6.3 选择方式

v1 不提供统一的 `EF_MODULES` 自动扫描入口。项目直接添加所需模块目录，例如在依赖顺序下：

```cmake
add_subdirectory(${FRAMEWORK_ROOT}/drivers/can ${CMAKE_BINARY_DIR}/modules/can)
add_subdirectory(${FRAMEWORK_ROOT}/middleware/can_tp ${CMAKE_BINARY_DIR}/modules/can_tp)
add_subdirectory(${FRAMEWORK_ROOT}/middleware/uds ${CMAKE_BINARY_DIR}/modules/uds)
```

只添加项目实际选择的模块及其依赖；不要对 `drivers/` 或 `middleware/` 整体调用 `add_subdirectory()`。模块目录被加入不等于它会自动出现在固件中，最终仍必须由应用目标链接。若后续允许“加入但不链接”，模块目标应使用 `EXCLUDE_FROM_ALL` 或由辅助函数管理，不能无意编译无关模块。

## 7. 平台、OS 与外部依赖

### 7.1 平台适配目标

`ef_platform_<platform>` 负责：

- 启动文件、向量表和必要的系统初始化；
- 系统时钟、基础定时和平台级复位；
- HAL 接口实现；
- 链接脚本、内存布局和必要的链接选项；
- 以私有方式集成芯片厂商 SDK；
- 目标平台不支持的 HAL 能力返回 `EF_ERR_NOT_SUPPORT` 或在编译期明确报错。

`ef_platform_<platform>` 不负责：

- 创建产品任务、调度协议栈或初始化业务模块；
- 包含通用模块逻辑；
- 把厂商 SDK 的 include 目录作为 `INTERFACE` 暴露给上层模块；
- 通过全局 `include_directories()` 或 `add_definitions()` 把平台配置扩散给所有目标。

平台目标的启动、链接脚本和必要链接选项是对应用目标可见的“使用要求”，但厂商 SDK 的头文件路径和库依赖不应成为模块的公共依赖。

### 7.2 OS 适配目标

`ef_os_<runtime>` 实现 OS API：

- `baremetal`：只提供裸机真实具备的临界区、时间、无阻塞能力；不能提供任务调度语义。
- `freertos`：包装 FreeRTOS 的任务、互斥锁、信号量、队列和时间能力，不向公共模块暴露 FreeRTOS 类型。
- `host`：仅用于主机测试，提供测试环境所需的 OS API 替身；其阻塞和调度语义不能当作目标板行为。

OS 适配目标对不支持的能力应返回 `EF_ERR_NOT_SUPPORT`，或在配置阶段明确禁止对应模块组合。host 适配也必须遵循该错误语义，不能在测试中悄悄让不支持的 API 永远成功。

### 7.3 外部依赖

- FreeRTOS 内核及其 MCU port 由项目/平台集成层提供；框架只提供 OS API 适配。适配目标需要的外部 RTOS 目标必须显式声明和校验。
- 芯片厂商 SDK 由平台适配包集成；框架不复制 SDK 源码，也不依赖 SDK 头文件已经被全局加入 include 路径。
- 外部依赖不得通过全局 `include_directories()`、`add_definitions()` 或隐式环境变量影响模块。项目必须通过目标依赖或明确的项目配置传入。
- 第一版不自动下载任何第三方库。引入新的外部库需要单独确认许可证、版本和构建方式。

## 8. 编译、工具链与配置

### 8.1 工具链

- 工具链文件负责选择编译器、CPU/FPU/浮点 ABI 和通用编译选项。例如 `arm-none-eabi-gcc.cmake` 应负责工具链的 ABI 级参数，避免不同目标用不同 ABI 编译后链接。
- 平台适配目标只负责平台内容（启动、链接脚本、设备宏、HAL 实现和 SDK 集成），不能只通过私有目标属性设置 ABI 参数，导致模块和其他目标使用不同 ABI。
- 主机测试使用 native 编译器，可以用 `host-gcc.cmake` 或默认工具链；只有需要锁定主机构建选项时才提供工具链文件。
- 不通过平台目标或模块目标修改全局 `CMAKE_C_FLAGS`。编译选项尽量限定在目标上；工具链级选项由工具链文件负责。
- 框架目标以 C99 编译，不依赖编译器私有扩展。平台和厂商 SDK 的移植细节可以留在平台适配内，但不能反向污染框架模块。

### 8.2 编译期配置

- 模块默认值放在 `include/<module>_config.h`，项目通过目标级编译定义覆盖。
- 影响公共结构体布局、公共常量或调用方 ABI 的配置必须通过 `PUBLIC` 编译定义传播；仅内部使用的配置可以使用 `PRIVATE`。
- 不允许创建包含所有模块选项的全局 `config.h`，也不允许为了让某个应用构建而修改模块默认配置头。
- 模块配置宏使用 `EF_<MODULE>_` 前缀，避免覆盖平台 SDK 的同名宏。
- 配置值在模块目标和所有包含其公共头的目标中必须一致。多个目标分别定义不同值时，不保证任何跨目标 ABI 兼容性。

### 8.3 警告与优化

- 警告选项应作为目标私有编译选项或由项目统一控制；框架目标不能把 `-Wall`、`-Werror` 等作为公共使用要求强加给项目或第三方代码。
- 优化等级和构建类型由项目决定；框架目标不应硬编码 `-O2` 等选项。
- 调试信息和断言策略由框架配置、项目构建类型和平台配置共同决定，不能在库代码中无条件 `abort()`。

## 9. 主机测试

主机测试是独立构建配置：

```powershell
cmake -S tests/host -B build/host -DEF_PLATFORM=host -DEF_OS=host -DEF_BUILD_TESTS=ON
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

要求：

- 测试配置使用 `EF_PLATFORM=host`、`EF_OS=host`，与目标固件构建分开。
- 测试入口根据要验证的模块显式添加模块目录；测试不链接目标平台目标，也不包含厂商 SDK。
- 测试可执行目标命名为 `test_<module>`；一个模块有多个测试场景时可以继续细分后缀。测试通过 CTest 注册。
- 测试基础设施只使用 C 标准库、CMake/CTest 和项目已有的最小断言工具，不默认引入第三方测试框架。
- 模块测试应替换 HAL、OS 和 port；测试中不调用真实外设初始化，不依赖板卡、时钟或 Flash。
- `EF_BUILD_TESTS` 在固件配置中保持 `OFF`；主机测试不能作为固件目标的一部分。
- 目标平台的可构建性由目标构建验证，不能由主机测试冒充；测试通过不代表目标板已经验证。

## 10. 项目集成示例

目标项目结构：

```text
projects/motor_app/
├── CMakeLists.txt
├── app/
│   └── main.c
├── bsp/
│   └── board.c
├── config/
└── linker/
```

项目入口示意：

```cmake
cmake_minimum_required(VERSION 3.20)
project(motor_app C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(EF_PLATFORM "stm32f4" CACHE STRING "MCU platform")
set(EF_OS "freertos" CACHE STRING "Runtime")

# 具体的 FreeRTOS 目标由项目和平台集成提供，不在框架内下载。
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../.. ${CMAKE_BINARY_DIR}/framework)

add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../drivers/can ${CMAKE_BINARY_DIR}/modules/can)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../drivers/flash ${CMAKE_BINARY_DIR}/modules/flash)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../middleware/can_tp ${CMAKE_BINARY_DIR}/modules/can_tp)
add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../../components/motor ${CMAKE_BINARY_DIR}/modules/motor)

add_executable(motor_app
    app/main.c
    bsp/board.c
)

target_link_libraries(motor_app
    PRIVATE
        ef_motor
        ef_can
        ef_can_tp
        ef_flash
        ef_platform_stm32f4
        ef_os_freertos
)
```

这份示例只展示集成骨架；`motor` 等模块的完整依赖（例如编码器或 PWM）必须按各自公共头和构建规范补齐，不能假设示例已经构成可构建工程。

集成规则：

- 项目先设置平台和运行环境，再添加框架目录；平台/OS 适配目标由框架根据变量添加。
- 依赖模块先于使用者添加，例如 `can` 先于 `can_tp`。
- 模块目录显式添加，最终链接时只链接需要的模块。不要把所有模块都加入项目后再依赖 `target_link_libraries` 过滤。
- 应用目标负责链接模块、一个平台目标和一个 OS 适配目标。平台/OS 的链接依赖使用 `PRIVATE`，不传播到模块。
- 项目业务代码不直接包含厂商 SDK 头文件；板级 BSP 若需要板级寄存器或厂商工具，应作为项目平台集成的一部分明确隔离。
- 项目可通过 `target_compile_definitions(ef_<module> ...)` 覆盖模块编译期配置；共享 ABI 时使用 `PUBLIC`，私有实现配置使用 `PRIVATE`。
- 平台或项目自定义链接脚本应通过平台目标或项目链接选项设置，不通过修改框架源文件实现。

固件构建示意：

```powershell
cmake -S projects/motor_app -B build/motor_app `
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain/arm-none-eabi-gcc.cmake `
  -DEF_PLATFORM=stm32f4 -DEF_OS=freertos
cmake --build build/motor_app
```

## 11. 与当前仓库的衔接

当前仓库与目标构建入口存在结构性差异：

- 根 `CMakeLists.txt` 是 ESP-IDF 5.x 的 demo 入口，使用 ESP-IDF 的 `project.cmake`。
- ESP32 demo 通过 `DEMO_MODULES` 和 `common/manifests/*.cmake` 选择模块，不是每个模块自带 CMake 目标。
- STM32F1 demo 通过 Keil 工程维护源文件和 include，不走 CMake 框架构建。
- 当前没有目标框架的 `ef_<module>` 目标、平台目标、OS 适配目标、主机测试目标或 `tests/host` 入口。

因此：

1. 这些规范不能在未完成迁移时直接用于替换现有根 CMake。同一个根 `CMakeLists.txt` 不能同时作为 ESP-IDF demo 入口和目标框架公共入口。
2. 先用独立构建入口建立框架骨架和验证工程，完成主机测试、STM32 裸机和 FreeRTOS 的构建验证后，再单独决策是否把仓库根目录切换为目标框架入口。
3. 现有 ESP32 demo/Keil 工程在迁移获得批准前保持原构建路径，避免因为引入框架规范而破坏现有产品验证。
4. 现有模块逐个迁移为 `ef_<module>` 目标时，要同时处理其厂商 SDK 依赖、port 选择和公共 API 契约，不能只加一个 `CMakeLists.txt` 就视为完成。
5. 迁移前不能声称新的 CMake 结构已经构建通过。当前环境没有可验证的通用 CMake 框架；首次落地时应实际执行主机测试和目标构建，记录未验证项。

## 12. 完成检查表

新增或调整构建结构时检查：

- [ ] 每个模块都有独立目标，源文件显式列出，没有用 `GLOB`。
- [ ] 模块没有链接具体平台或 OS 适配目标，只链接 HAL/OS 接口和下层模块。
- [ ] 模块没有把厂商 SDK 或 RTOS 头文件变成公共依赖。
- [ ] 模块缺少平台 port、运行环境适配或依赖模块时，配置阶段能明确失败。
- [ ] 公共 include、内部 include 和 port include 的可见性正确。
- [ ] 公共模块依赖使用 `PUBLIC`，实现依赖使用 `PRIVATE`。
- [ ] 项目显式选择平台、OS 和模块；一次配置没有混用多个平台或 OS。
- [ ] 应用目标显式链接模块、平台和 OS 适配目标；没有通过源文件复制绕过模块目标。
- [ ] 主机测试可以在独立构建目录中配置、构建和运行，且不依赖目标工具链或真实硬件。
- [ ] 测试目标没有进入固件构建；`EF_BUILD_TESTS` 在固件配置中为 `OFF`。
- [ ] 未修改当前 ESP32/STM32 demo 的构建路径，除非本次任务明确包含迁移。
- [ ] 已运行当前环境可执行的构建或测试；无法验证的项目在结果中明确说明。
