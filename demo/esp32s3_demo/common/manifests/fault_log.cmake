# 模块清单：fault_log
# 根据 DEMO_PLATFORM 选择对应端口。

set(DEMO_MODULE_FILES
    "${DEMO_MODULE_ROOT}/fault_log/core/fault_log.c"
    "${DEMO_MODULE_ROOT}/fault_log/core/fault_log_store.c"
)
if(DEMO_PLATFORM STREQUAL "esp32")
    list(APPEND DEMO_MODULE_FILES
        "${DEMO_MODULE_ROOT}/fault_log/port/esp32_fault_log_port.c"
    )
else()
    message(FATAL_ERROR "fault_log: 未适配平台 ${DEMO_PLATFORM}")
endif()
set(DEMO_MODULE_INCLUDES
    "${DEMO_MODULE_ROOT}/fault_log/include"
    "${DEMO_MODULE_ROOT}/fault_log/port"
)
set(DEMO_MODULE_DEPENDS "")
