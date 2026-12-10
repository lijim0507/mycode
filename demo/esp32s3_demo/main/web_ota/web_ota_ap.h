#ifndef __WEB_OTA_AP_H_
#define __WEB_OTA_AP_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 启动 SoftAP（非阻塞，AP 起来后 DHCP 服务在后台工作）
 *
 * 已启动时重复调用直接返回 0。
 *
 * @param p_ssid     AP 名称；NULL = 默认前缀 + MAC 末 2 字节（保证同场不重名）
 * @param p_password AP 口令 8..63 字节；NULL = 默认口令；空串 = 开放网络
 * @return 0 成功, -1 netif / 事件循环 / WiFi 初始化或启动失败
 */
int web_ota_ap_start(const char *p_ssid, const char *p_password);

/**
 * @brief 停止并反初始化 SoftAP（幂等）
 */
void web_ota_ap_stop(void);

/**
 * @brief 当前 AP 名称（静态存储，未启动时为空串）
 */
const char *web_ota_ap_get_ssid(void);

/**
 * @brief 当前 AP 地址文本（静态存储，未启动时为空串）
 */
const char *web_ota_ap_get_ip(void);

#ifdef __cplusplus
}
#endif

#endif

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
