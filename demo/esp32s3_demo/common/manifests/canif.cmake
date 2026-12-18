# 模块清单：canif
# CanIf 使用自带的 canif_port_t，不复用 framework/include/can_port.h。

set(DEMO_MODULE_FILES
    "${DEMO_MODULE_ROOT}/drivers/bus/canif/core/canif.c"
)
if(DEMO_PLATFORM STREQUAL "esp32")
    list(APPEND DEMO_MODULE_FILES
        "${DEMO_PLATFORM_ROOT}/esp32/esp32s3/canif/esp32_canif_port.c"
    )
else()
    message(FATAL_ERROR "canif: 未适配平台 ${DEMO_PLATFORM}")
endif()
set(DEMO_MODULE_INCLUDES
    "${DEMO_MODULE_ROOT}/drivers/bus/canif/include"
    "${DEMO_MODULE_ROOT}/drivers/bus/canif/port"
    "${DEMO_FRAMEWORK_ROOT}/include"
)
set(DEMO_MODULE_DEPENDS "")
