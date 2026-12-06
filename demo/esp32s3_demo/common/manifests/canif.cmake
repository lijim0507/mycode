# 模块清单：canif
# CanIf 自带 include/port 类型，不再依赖 port demo。

set(DEMO_MODULE_FILES
    "${DEMO_MODULE_ROOT}/canif/core/canif.c"
)
if(DEMO_PLATFORM STREQUAL "esp32")
    list(APPEND DEMO_MODULE_FILES
        "${DEMO_MODULE_ROOT}/canif/port/esp32_canif_port.c"
    )
else()
    message(FATAL_ERROR "canif: 未适配平台 ${DEMO_PLATFORM}")
endif()
set(DEMO_MODULE_INCLUDES
    "${DEMO_MODULE_ROOT}/canif/include"
    "${DEMO_MODULE_ROOT}/canif/port"
)
set(DEMO_MODULE_DEPENDS "")
