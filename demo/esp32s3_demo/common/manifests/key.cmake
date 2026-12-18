# 模块清单：key
# 有效电平与回调由 main/key/key_demo.c 的配置表提供，port 只配引脚与上下拉。

set(DEMO_MODULE_FILES
    "${DEMO_MODULE_ROOT}/components/key/core/key.c"
    "${DEMO_MODULE_ROOT}/components/key/core/key_event.c"
    "${DEMO_MODULE_ROOT}/components/key/core/key_state.c"
)
if(DEMO_PLATFORM STREQUAL "esp32")
    list(APPEND DEMO_MODULE_FILES
        "${DEMO_PLATFORM_ROOT}/esp32/esp32s3/key/esp32_key_port.c"
    )
else()
    message(FATAL_ERROR "key: 未适配平台 ${DEMO_PLATFORM}")
endif()
set(DEMO_MODULE_INCLUDES
    "${DEMO_MODULE_ROOT}/components/key/include"
    "${DEMO_MODULE_ROOT}/components/key/port"
)
set(DEMO_MODULE_DEPENDS "")
