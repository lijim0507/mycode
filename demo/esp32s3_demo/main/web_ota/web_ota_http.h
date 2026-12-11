#ifndef __WEB_OTA_HTTP_H_
#define __WEB_OTA_HTTP_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/

#include <stdbool.h>
#include <stdint.h>

#include "web_ota.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 启动 HTTP 服务并挂载页面与全部操作
 *
 * 路由按"操作"划分，一个操作一个处理函数（实现在 web_ota_http.c）：
 *
 *   GET  /            打开 OTA 页
 *   GET  /ota         打开 OTA 页（与 / 同一个页面）
 *   GET  /api/status  查询升级状态
 *   POST /api/upload  上传固件镜像（原始二进制 body，按 Content-Length 收取）
 *   POST /api/ota     执行 OTA：切启动槽（按 p_reboot 决定是否延时重启）
 *
 * 新增网页操作时：在 web_ota_http.c 里加一个处理函数 + 一条路由，
 * 不需要改本头文件，也不需要动上层。
 *
 * @param port               监听端口；0 = WEB_OTA_DEFAULT_PORT
 * @param p_project          允许的镜像工程名；NULL 或空串 = 不校验
 * @param reboot_after_apply 执行 OTA 后是否自动重启
 * @return 0 成功, -1 参数非法, -2 httpd_start 失败, -3 路由注册失败
 */
int web_ota_http_start(uint16_t port, const char *p_project, bool reboot_after_apply);

/**
 * @brief 停止 HTTP 服务（幂等）
 */
void web_ota_http_stop(void);

/**
 * @brief 执行 OTA：把已暂存的镜像设为下次启动分区（只切槽，不重启）
 *
 * @return 0 成功, -1 当前没有已就绪的镜像, -2 esp_ota_set_boot_partition 失败
 */
int web_ota_http_apply(void);

/**
 * @brief 取状态快照（页面 JSON 与外部查询共用这一份数据）
 *
 * @param out 输出缓冲；NULL 时忽略
 */
void web_ota_http_get_status(web_ota_status_t *out);

#ifdef __cplusplus
}
#endif

#endif

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
