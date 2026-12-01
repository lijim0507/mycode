set(DEMO_PLATFORM "esp32")

# 本 demo 使用的模块；只有列在这里的模块参与编译。
# 按需取消注释，例如：
#   utility
#   ws2812
set(DEMO_MODULES
    inmp441
    fct-protocol
)

include("${CMAKE_CURRENT_LIST_DIR}/../common/demo_modules.cmake")

# BLE 官方样例：demo/esp32s3_demo/ble/，由 main.c 调用 ble_demo_start()
set(DEMO_BLE_DIR "${CMAKE_CURRENT_LIST_DIR}/../ble")
file(GLOB DEMO_BLE_SRCS
    "${DEMO_BLE_DIR}/main.c"
    "${DEMO_BLE_DIR}/src/*.c"
)

idf_component_register(
    SRCS
        "main.c"
        "fct_demo.c"
        ${DEMO_SRCS}
        ${DEMO_BLE_SRCS}
    INCLUDE_DIRS
        "."
    PRIV_REQUIRES
        driver
        esp_timer
        freertos
        bt
        nvs_flash
)

target_include_directories(${COMPONENT_LIB} PRIVATE
    ${DEMO_INC_DIRS}
    "${DEMO_BLE_DIR}/include"
)
