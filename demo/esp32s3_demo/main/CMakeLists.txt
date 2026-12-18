set(DEMO_PLATFORM "esp32")
set(DEMO_OS "freertos")

# 本 demo 使用的模块；只有列在这里的模块参与编译。
# 按需取消注释，例如：
#   utility
#   ws2812
set(DEMO_MODULES
    inmp441
    fct-protocol
    canif
    isotp
    uds
    key
)

include("${CMAKE_CURRENT_LIST_DIR}/../common/demo_modules.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../common/demo_os.cmake")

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

# 网页 OTA 功能层：main/web_ota/
# 页面用 EMBED_FILES 嵌入，符号名由构建系统按文件 basename 生成
# （_binary_ota_page_html_start），所以引用处不写目录。
set(DEMO_WEB_OTA_DIR "${CMAKE_CURRENT_LIST_DIR}/web_ota")
set(DEMO_WEB_OTA_SRCS
    "${DEMO_WEB_OTA_DIR}/web_ota.c"
    "${DEMO_WEB_OTA_DIR}/web_ota_ap.c"
    "${DEMO_WEB_OTA_DIR}/web_ota_http.c"
    "${DEMO_WEB_OTA_DIR}/web_ota_flash.c"
)

# demo 包装层按功能分目录：canif/、fct/、inmp441/、key/；ble/ 与 web_ota/ 各自成层（见上）。
idf_component_register(
    SRCS
        "main.c"
        "canif/canif_demo.c"
        "fct/fct_demo.c"
        "inmp441/inmp441_demo.c"
        "key/key_demo.c"
        ${DEMO_SRCS}
        ${DEMO_OS_SRCS}
        ${DEMO_BLE_SRCS}
        ${DEMO_WEB_OTA_SRCS}
    INCLUDE_DIRS
        "."
        "web_ota"
        "canif"
        "fct"
        "inmp441"
        "key"
    PRIV_REQUIRES
        driver
        esp_driver_twai
        esp_timer
        esp_system
        freertos
        bt
        nvs_flash
        esp_wifi
        esp_netif
        esp_event
        esp_http_server
        app_update
        esp_app_format
        esp_hw_support
        spi_flash
    EMBED_FILES
        "web_ota/page/ota_page.html"
)

target_include_directories(${COMPONENT_LIB} PRIVATE
    ${DEMO_INC_DIRS}
    "${DEMO_FRAMEWORK_ROOT}/include"
    "${DEMO_BLE_DIR}"
    "${DEMO_BLE_DIR}/stack"
    "${DEMO_BLE_DIR}/service"
)

# CanIf demo：TWAI 默认 GPIO21(TX)/GPIO22(RX)、500 kbps。
# 单板自测使用 NO_ACK；接第二个 CAN 节点时改成 TWAI_MODE_NORMAL。
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    CANIF_TWAI_MODE=TWAI_MODE_NO_ACK
)
