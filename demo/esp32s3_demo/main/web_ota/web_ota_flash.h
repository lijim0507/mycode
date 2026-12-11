#ifndef __WEB_OTA_FLASH_H_
#define __WEB_OTA_FLASH_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/

#include <stdint.h>

#include "web_ota.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/** @brief 一次成功暂存的镜像信息。 */
typedef struct
{
    char version[WEB_OTA_TEXT_MAX];     /**< 镜像内 esp_app_desc_t.version */
    char project[WEB_OTA_TEXT_MAX];     /**< 镜像内 esp_app_desc_t.project_name */
    char partition[WEB_OTA_PARTITION_MAX]; /**< 写入的分区名（ota_0 / ota_1） */
} web_ota_flash_info_t;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 记录当前运行版本，并关闭 bootloader 的回滚待确认态
 *
 * 只在整套服务初始化成功后调用；失败时保持待确认，让 bootloader 自行回滚。
 */
void web_ota_flash_confirm_boot(void);

/**
 * @brief 当前运行固件的版本串（静态存储，未初始化时为空串）
 */
const char *web_ota_flash_running_version(void);

/**
 * @brief 打开一次写入：选中非运行槽并预擦除
 *
 * @param total 本次镜像总字节数（= HTTP Content-Length）
 * @return 0 成功, -1 已有会话 / 没有 OTA 分区 / esp_ota_begin 失败
 */
int web_ota_flash_open(uint32_t total);

/**
 * @brief 顺序写入一块镜像数据
 *
 * @param p_data 数据首地址
 * @param len    字节数
 * @return 0 成功, -1 当前没有打开的会话或写 flash 失败
 */
int web_ota_flash_write(const void *p_data, uint32_t len);

/**
 * @brief 结束写入：校验镜像并读回 esp_app_desc_t
 *
 * 工程名与 p_expected_project 不一致时拒绝；p_expected_project 为 NULL
 * 或空串表示不校验工程名。
 *
 * @param p_expected_project 期望的工程名
 * @param p_out              成功时回填镜像信息；可为 NULL
 * @return 0 成功, -1 校验失败, -2 工程名不匹配
 */
int web_ota_flash_finish(const char *p_expected_project, web_ota_flash_info_t *p_out);

/**
 * @brief 放弃本次写入，只丢非运行槽里的半截数据
 */
void web_ota_flash_abort(void);

/**
 * @brief 把暂存的分区设为下次启动槽（不重启）
 *
 * @return 0 成功, -1 没有暂存分区, -2 esp_ota_set_boot_partition 失败
 */
int web_ota_flash_apply(void);

#ifdef __cplusplus
}
#endif

#endif

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
