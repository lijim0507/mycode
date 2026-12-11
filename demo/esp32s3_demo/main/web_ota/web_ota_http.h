#ifndef __WEB_OTA_HTTP_H_
#define __WEB_OTA_HTTP_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief HTTP 层与上传策略层之间的回调集合
 *
 * 全部回调都在 httpd 任务上下文串行执行，不需要额外加锁；实现不得长时间阻塞。
 */
typedef struct
{
    /** @brief 收到上传请求头后调用，决定是否受理；0 = 受理，非 0 = 拒绝 */
    int (*on_begin)(uint32_t total);

    /** @brief 收到一块镜像数据；0 = 继续，非 0 = 中止本次上传 */
    int (*on_write)(const void *p_data, uint32_t len);

    /** @brief 全部字节收完，校验并暂存；0 = 成功，非 0 = 镜像被拒 */
    int (*on_finish)(void);

    /** @brief 上传失败或客户端中断（幂等） */
    void (*on_abort)(void);

    /** @brief 组装 `GET /api/status` 的状态 JSON（NUL 结尾） */
    void (*on_status_json)(char *p_buf, uint32_t size);

    /** @brief 执行 apply；*p_reboot 由实现决定是否自动重启 */
    int (*on_apply)(bool *p_reboot);
} web_ota_http_cb_t;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 启动 HTTP 服务并挂载 5 个 URI
 *
 *   GET  /            打开 OTA 页
 *   GET  /ota         打开 OTA 页（与 / 同一个页面）
 *   GET  /api/status  查询升级状态 JSON
 *   POST /api/upload  上传固件镜像（原始二进制 body，按 Content-Length 收取）
 *   POST /api/ota     执行 OTA：切启动槽（成功后按 p_reboot 决定是否延时重启）
 *
 * @param port 监听端口；0 = 80
 * @param p_cb 回调集合，任一必填项为空会被拒绝
 * @return 0 成功, -1 参数非法, -2 httpd_start 失败, -3 路由注册失败
 */
int web_ota_http_start(uint16_t port, const web_ota_http_cb_t *p_cb);

/**
 * @brief 停止 HTTP 服务（幂等）
 */
void web_ota_http_stop(void);

#ifdef __cplusplus
}
#endif

#endif

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
