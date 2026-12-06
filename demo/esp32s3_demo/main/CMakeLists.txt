set(DEMO_PLATFORM "esp32")

# 本 demo 使用的模块；只有列在这里的模块参与编译。
# 按需取消注释，例如：
#   utility
#   ws2812
set(DEMO_MODULES
    inmp441
    fct-protocol
    fault_log
    canif
    can_diag
)

include("${CMAKE_CURRENT_LIST_DIR}/../common/demo_modules.cmake")

# BLE 功能层：main/ble/
# 显式列出源文件而不是 GLOB：GLOB 在配置阶段求值，
# 增删文件后不 reconfigure 会指向已删除的文件。
set(DEMO_BLE_DIR "${CMAKE_CURRENT_LIST_DIR}/ble")
set(DEMO_BLE_SRCS
    "${DEMO_BLE_DIR}/ble.c"
    "${DEMO_BLE_DIR}/stack/gap.c"
    "${DEMO_BLE_DIR}/stack/gatt_common.c"
    "${DEMO_BLE_DIR}/service/heartbeat.c"
    "${DEMO_BLE_DIR}/service/led.c"
    "${DEMO_BLE_DIR}/service/ble_log.c"
)

idf_component_register(
    SRCS
        "main.c"
        "canif_demo.c"
        "fct_demo.c"
        "inmp441_demo.c"
        ${DEMO_SRCS}
        ${DEMO_BLE_SRCS}
    INCLUDE_DIRS
        "."
    PRIV_REQUIRES
        driver
        esp_driver_twai
        esp_timer
        esp_system
        freertos
        bt
        nvs_flash
)

target_include_directories(${COMPONENT_LIB} PRIVATE
    ${DEMO_INC_DIRS}
    "${DEMO_BLE_DIR}"
    "${DEMO_BLE_DIR}/stack"
    "${DEMO_BLE_DIR}/service"
)

# CanIf demo：TWAI 默认 GPIO21(TX)/GPIO22(RX)、500 kbps。
# 单板自测使用 NO_ACK；接第二个 CAN 节点时改成 TWAI_MODE_NORMAL。
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    CANIF_TWAI_MODE=TWAI_MODE_NO_ACK
)
