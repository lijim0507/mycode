#ifndef __WEB_OTA_H_
#define __WEB_OTA_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/** @brief 版本串 / 工程名文本缓冲（含结尾 NUL）。 */
#define WEB_OTA_TEXT_MAX            (32)

/** @brief OTA 分区名缓冲（"ota_0" / "ota_1" + NUL）。 */
#define WEB_OTA_PARTITION_MAX       (16)

/** @brief 默认 SoftAP 口令（WPA2-PSK，长度须 8..63）。 */
#define WEB_OTA_DEFAULT_PASSWORD    "12345678"

/** @brief 默认 SoftAP 名称前缀，后面接 MAC 末 2 字节。 */
#define WEB_OTA_DEFAULT_SSID_PREFIX "ESP32S3-DEMO-"

/** @brief 默认 HTTP 端口。 */
#define WEB_OTA_DEFAULT_PORT        (80)

/** @brief 网页上传单块字节数（也是 httpd_req_recv 的单次上限）。 */
#define WEB_OTA_CHUNK_SIZE          (4096)

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/** @brief 上传状态机。 */
typedef enum
{
    WEB_OTA_STATE_IDLE = 0,     /**< 空闲：可以开始新的上传 */
    WEB_OTA_STATE_RECEIVING,    /**< 正在接收镜像 */
    WEB_OTA_STATE_STAGED,       /**< 镜像已校验并写入非运行槽，等待 apply */
    WEB_OTA_STATE_ERROR,        /**< 上一次上传或校验失败 */
} web_ota_state_t;

/** @brief 初始化配置；传 NULL 表示全部默认值（含 apply 后自动重启）。 */
typedef struct
{
    const char *ap_ssid;                /**< SoftAP 名称；NULL = WEB_OTA_DEFAULT_SSID_PREFIX + MAC 末 2 字节 */
    const char *ap_password;            /**< SoftAP 口令；NULL = WEB_OTA_DEFAULT_PASSWORD；空串 = 开放网络 */
    uint16_t    http_port;              /**< HTTP 端口；0 = WEB_OTA_DEFAULT_PORT */
    const char *expected_project_name;  /**< 只接受该工程名的镜像；NULL = "esp32s3_demo"；空串 = 不校验 */
    bool        reboot_after_apply;     /**< apply 后是否自动重启；config 为 NULL 时按 true 处理 */
} web_ota_config_t;

/** @brief 对外状态快照。 */
typedef struct
{
    web_ota_state_t state;                      /**< 当前状态 */
    uint32_t received;                          /**< 已接收字节数 */
    uint32_t total;                             /**< 本次声明总字节数（0 = 无上传会话） */
    char running_version[WEB_OTA_TEXT_MAX];     /**< 当前运行固件版本 */
    char new_version[WEB_OTA_TEXT_MAX];         /**< 已暂存镜像的版本（未 staged 时为空串） */
    char project[WEB_OTA_TEXT_MAX];             /**< 已暂存镜像的工程名 */
    char partition[WEB_OTA_PARTITION_MAX];      /**< 暂存目标分区名 */
} web_ota_status_t;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/*
 * 本目录提供"网页上传固件并升级本机"的完整功能（B1：只升本机，不做从机分发）：
 *
 *   web_ota.c        生命周期与门面：配置、NVS/SoftAP/HTTP 起停、对外 API 转发
 *   web_ota_ap.c     SoftAP 胶水：esp_netif + esp_wifi + 事件
 *   web_ota_http.c   操作实现：路由表、上传会话状态、状态 JSON、执行 OTA 与重启
 *   web_ota_slot.c   镜像层：esp_ota 三阶段、镜像工程名校验、切启动槽、回滚确认
 *   page/ota_page.html  网页本体（CMake 里以 EMBED_FILES 嵌入）
 *
 * 加新的网页操作时只改 web_ota_http.c：加一个处理函数、按操作分区加一条路由；
 * 回调只保留给"需求固定的接口"（当前没有），不随网页操作增长。
 *
 * 三条边界规则（改动时保持）：
 *   1. 只有 web_ota_slot.c 包含 esp_ota_ops.h / esp_app_format.h；
 *   2. 只有 web_ota_ap.c / web_ota_http.c 包含 esp_wifi.h / esp_http_server.h；
 *   3. 应用只包含 web_ota.h，其余头文件都是本目录内部接口。
 *
 * 典型用法：
 *
 *   web_ota_init(NULL);                  // 默认 SSID/口令/端口，apply 后自动重启
 *   web_ota_init(&(web_ota_config_t){ .reboot_after_apply = false });
 *                                        // 只切启动槽，重启交给应用
 */

/**
 * @brief 初始化网页 OTA：NVS → SoftAP → HTTP 服务 → 回滚确认
 *
 * 初始化顺序不能变：WiFi 依赖 NVS；回滚确认放在最后，只有整套服务
 * 起来才算本次启动"健康"，否则让 bootloader 回滚到上一版。
 *
 * @param config 初始化配置；NULL 使用全部默认值
 * @return 0 成功, -1 NVS 或 SoftAP 启动失败, -2 HTTP 服务启动失败
 */
int web_ota_init(const web_ota_config_t *config);

/**
 * @brief 停止 HTTP 服务与 SoftAP，并清理内部状态
 *
 * 幂等：未初始化时直接返回。半截上传在这里被丢弃。
 */
void web_ota_deinit(void);

/**
 * @brief 把已暂存的镜像设为下次启动分区（只切槽，不重启）
 *
 * @return 0 成功, -1 当前没有已暂存镜像, -2 esp_ota_set_boot_partition 失败
 */
int web_ota_apply(void);

/**
 * @brief 取状态快照
 *
 * @param out 输出缓冲；NULL 时忽略
 */
void web_ota_get_status(web_ota_status_t *out);

#ifdef __cplusplus
}
#endif

#endif

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
