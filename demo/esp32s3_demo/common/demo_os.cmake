# ============================================================================
# ESP32 demo 运行环境选择
#
# 在本 demo 的 main/CMakeLists.txt 中：
#   set(DEMO_OS "freertos")
#   include("${CMAKE_CURRENT_LIST_DIR}/../common/demo_os.cmake")
#
# 展开后得到：
#   DEMO_OS_SRCS  运行环境实现源文件（绝对路径，已附带 framework/include 路径）
# ============================================================================

get_filename_component(DEMO_OS_COMMON_DIR "${CMAKE_CURRENT_LIST_DIR}" ABSOLUTE)
get_filename_component(DEMO_OS_REPO_ROOT "${DEMO_OS_COMMON_DIR}/../../.." ABSOLUTE)
set(DEMO_OS_ROOT "${DEMO_OS_REPO_ROOT}/platform/os")

if(NOT DEMO_OS)
    message(FATAL_ERROR "请先设置 DEMO_OS（ESP32 demo 为 freertos）")
endif()

if(NOT DEMO_OS STREQUAL "freertos")
    message(FATAL_ERROR "ESP32 demo 只支持 DEMO_OS=freertos，当前为 ${DEMO_OS}")
endif()

set(DEMO_OS_SRCS
    "${DEMO_OS_ROOT}/${DEMO_OS}/os_mutex.c"
    "${DEMO_OS_ROOT}/${DEMO_OS}/os_sem.c"
    "${DEMO_OS_ROOT}/${DEMO_OS}/os_time.c"
    "${DEMO_OS_ROOT}/${DEMO_OS}/os_critical.c"
    "${DEMO_OS_ROOT}/${DEMO_OS}/os_common.c"
    "${DEMO_OS_ROOT}/${DEMO_OS}/os_task.c"
)
set(DEMO_OS_INCLUDE_DIR
    "${DEMO_OS_REPO_ROOT}/framework/include"
)

foreach(_demo_os_src ${DEMO_OS_SRCS})
    if(NOT EXISTS "${_demo_os_src}")
        message(FATAL_ERROR "运行环境 ${DEMO_OS} 缺少实现文件: ${_demo_os_src}")
    endif()
endforeach()

# OS 实现只给自己的源文件加 framework/include，避免把公共头隐式暴露给所有模块。
# ESP-IDF 的 component_get_requirements 会用脚本模式 include 本文件，该模式不支持
# set_source_files_properties；只在真正配置构建时设置源文件属性。
if(NOT CMAKE_SCRIPT_MODE_FILE)
    set_source_files_properties(${DEMO_OS_SRCS} PROPERTIES
        INCLUDE_DIRECTORIES "${DEMO_OS_INCLUDE_DIR}"
    )
endif()

message(STATUS "demo: 运行环境=${DEMO_OS}")
