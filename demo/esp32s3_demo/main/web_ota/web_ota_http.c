/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/

#define TAG "WEB_OTA_HTTP"

#include "web_ota_http.h"

#include <stdio.h>
#include <string.h>
#include <sys/types.h>

#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"

#include "web_ota.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/** @brief apply 成功后延时多久重启（ms）：留出时间把 HTTP 响应发完。 */
#define WEB_OTA_HTTP_REBOOT_DELAY_MS    (1000)

/** @brief 状态 JSON 缓冲长度。 */
#define WEB_OTA_HTTP_JSON_MAX           (512)

/** @brief 允许的最大上传字节数（4 MB），挡住异常请求。 */
#define WEB_OTA_HTTP_BODY_MAX           (4U * 1024U * 1024U)

/* URI 按"操作"命名：页面能用到的四个操作各占一个，页面里的 fetch 与这里一一对应。 */
#define WEB_OTA_HTTP_URI_PAGE           "/"             /**< 打开升级页 */
#define WEB_OTA_HTTP_URI_PAGE_ALT       "/upgrade"      /**< 同上（别名，便于直接输入地址） */
#define WEB_OTA_HTTP_URI_STATUS         "/api/status"   /**< 查询升级状态 */
#define WEB_OTA_HTTP_URI_UPLOAD         "/api/upload"   /**< 上传固件镜像 */
#define WEB_OTA_HTTP_URI_UPGRADE        "/api/upgrade"  /**< 执行升级：切启动槽并按需重启 */

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

/**
 * @brief `GET /` 与 `GET /upgrade`：返回内嵌网页
 *
 * @param p_req HTTP 请求
 * @return esp_err_t
 */
static esp_err_t web_ota_http_page_get(httpd_req_t *p_req);

/**
 * @brief `GET /api/status`：返回升级状态 JSON
 *
 * @param p_req HTTP 请求
 * @return esp_err_t
 */
static esp_err_t web_ota_http_status_get(httpd_req_t *p_req);

/**
 * @brief `POST /api/upload`：按 Content-Length 流式接收镜像并交给策略层
 *
 * @param p_req HTTP 请求
 * @return esp_err_t
 */
static esp_err_t web_ota_http_upload_post(httpd_req_t *p_req);

/**
 * @brief `POST /api/upgrade`：切换启动槽，必要时延时重启
 *
 * @param p_req HTTP 请求
 * @return esp_err_t
 */
static esp_err_t web_ota_http_upgrade_post(httpd_req_t *p_req);

/**
 * @brief 注册一条 URI 路由
 *
 * @param uri    URI 文本
 * @param method HTTP 方法
 * @param p_fn   处理函数
 * @return 0 成功，非 0 失败
 */
static int web_ota_http_register(const char *uri, httpd_method_t method, esp_err_t (*p_fn)(httpd_req_t *));

/**
 * @brief 安排一次延时重启
 *
 * @return 0 成功，-1 定时器创建失败
 */
static int web_ota_http_schedule_restart(void);

/**
 * @brief 延时重启定时器回调
 *
 * @param p_arg 未使用
 */
static void web_ota_http_restart_timer(void *p_arg);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/** @brief 页面资源由 CMake 的 EMBED_FILES 按文件 basename 生成。 */
extern const unsigned char ota_page_html_start[] asm("_binary_ota_page_html_start");
extern const unsigned char ota_page_html_end[] asm("_binary_ota_page_html_end");

/** @brief 运行中的 HTTP 服务句柄；NULL = 未启动。 */
static httpd_handle_t g_server;

/** @brief 策略层回调。 */
static const web_ota_http_cb_t *g_cb;

/** @brief 接收缓冲（单会话、httpd 任务串行使用）。 */
static char g_recv_buf[WEB_OTA_CHUNK_SIZE];

/** @brief 状态 JSON 缓冲（httpd 任务串行使用，避免占任务栈）。 */
static char g_json[WEB_OTA_HTTP_JSON_MAX];

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

int web_ota_http_start(uint16_t port, const web_ota_http_cb_t *p_cb)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    esp_err_t ret;

    if ((p_cb == NULL) || (p_cb->on_begin == NULL) || (p_cb->on_write == NULL) || (p_cb->on_finish == NULL) ||
        (p_cb->on_abort == NULL) || (p_cb->on_status_json == NULL) || (p_cb->on_apply == NULL))
    {
        ESP_LOGE(TAG, "invalid callback table");
        return -1;
    }

    if (g_server != NULL)
    {
        return 0;
    }

    g_cb = p_cb;

    config.server_port = (port == 0U) ? WEB_OTA_DEFAULT_PORT : port;
    config.max_uri_handlers = 5;
    config.stack_size = 8192;
    config.lru_purge_enable = true;
    /* 上传大文件时单块间隔可能较长，等慢客户端而不是立刻断链 */
    config.recv_wait_timeout = 15;
    config.send_wait_timeout = 15;

    ret = httpd_start(&g_server, &config);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "httpd_start failed: %s", esp_err_to_name(ret));
        g_server = NULL;
        g_cb = NULL;
        return -2;
    }

    if ((web_ota_http_register(WEB_OTA_HTTP_URI_PAGE, HTTP_GET, web_ota_http_page_get) != 0) ||
        (web_ota_http_register(WEB_OTA_HTTP_URI_PAGE_ALT, HTTP_GET, web_ota_http_page_get) != 0) ||
        (web_ota_http_register(WEB_OTA_HTTP_URI_STATUS, HTTP_GET, web_ota_http_status_get) != 0) ||
        (web_ota_http_register(WEB_OTA_HTTP_URI_UPLOAD, HTTP_POST, web_ota_http_upload_post) != 0) ||
        (web_ota_http_register(WEB_OTA_HTTP_URI_UPGRADE, HTTP_POST, web_ota_http_upgrade_post) != 0))
    {
        (void)httpd_stop(g_server);
        g_server = NULL;
        g_cb = NULL;
        return -3;
    }

    ESP_LOGI(TAG, "http server on port %u", (unsigned)config.server_port);
    return 0;
}

void web_ota_http_stop(void)
{
    if (g_server == NULL)
    {
        return;
    }

    (void)httpd_stop(g_server);
    g_server = NULL;
    g_cb = NULL;
    ESP_LOGI(TAG, "http server stopped");
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

static esp_err_t web_ota_http_page_get(httpd_req_t *p_req)
{
    const uint32_t len = (uint32_t)(ota_page_html_end - ota_page_html_start);

    (void)httpd_resp_set_type(p_req, "text/html");
    return httpd_resp_send(p_req, (const char *)ota_page_html_start, (ssize_t)len);
}

static esp_err_t web_ota_http_status_get(httpd_req_t *p_req)
{
    g_cb->on_status_json(g_json, sizeof(g_json));
    (void)httpd_resp_set_type(p_req, "application/json");
    return httpd_resp_sendstr(p_req, g_json);
}

static esp_err_t web_ota_http_upload_post(httpd_req_t *p_req)
{
    int32_t remaining;
    esp_err_t ret = ESP_OK;

    if ((p_req->content_len <= 0) || ((uint32_t)p_req->content_len > WEB_OTA_HTTP_BODY_MAX))
    {
        return httpd_resp_send_err(p_req, HTTPD_400_BAD_REQUEST, "invalid content length");
    }

    if (g_cb->on_begin((uint32_t)p_req->content_len) != 0)
    {
        return httpd_resp_send_err(p_req, HTTPD_409_CONFLICT, "upload rejected (busy or bad size)");
    }

    remaining = (int32_t)p_req->content_len;
    while (remaining > 0)
    {
        uint32_t want = ((uint32_t)remaining > sizeof(g_recv_buf)) ? (uint32_t)sizeof(g_recv_buf)
                                                                   : (uint32_t)remaining;
        int got = httpd_req_recv(p_req, g_recv_buf, want);

        if (got == HTTPD_SOCK_ERR_TIMEOUT)
        {
            /* 超时不等于失败：继续等剩余字节 */
            continue;
        }
        if (got <= 0)
        {
            ESP_LOGW(TAG, "client disconnected at %u/%u", (unsigned)(p_req->content_len - remaining),
                     (unsigned)p_req->content_len);
            ret = ESP_FAIL;
            break;
        }
        if (g_cb->on_write(g_recv_buf, (uint32_t)got) != 0)
        {
            ESP_LOGE(TAG, "write rejected at %u/%u", (unsigned)(p_req->content_len - remaining),
                     (unsigned)p_req->content_len);
            ret = ESP_FAIL;
            break;
        }

        remaining -= got;
    }

    if (ret != ESP_OK)
    {
        g_cb->on_abort();
        return httpd_resp_send_err(p_req, HTTPD_500_INTERNAL_SERVER_ERROR, "upload aborted");
    }

    if (g_cb->on_finish() != 0)
    {
        /* 镜像格式非法或工程名不匹配：旧固件仍然完好 */
        return httpd_resp_send_err(p_req, HTTPD_400_BAD_REQUEST, "image rejected");
    }

    (void)httpd_resp_set_type(p_req, "application/json");
    return httpd_resp_sendstr(p_req, "{\"ok\":1}");
}

static esp_err_t web_ota_http_upgrade_post(httpd_req_t *p_req)
{
    bool reboot = false;
    char json[64];

    if (g_cb->on_apply(&reboot) != 0)
    {
        return httpd_resp_send_err(p_req, HTTPD_409_CONFLICT, "nothing staged");
    }

    (void)snprintf(json, sizeof(json), "{\"ok\":1,\"reboot\":%d}", (reboot) ? 1 : 0);
    (void)httpd_resp_set_type(p_req, "application/json");
    (void)httpd_resp_sendstr(p_req, json);

    /* 先把响应发出去，再延时重启：否则浏览器只会看到连接中断 */
    if (reboot)
    {
        (void)web_ota_http_schedule_restart();
    }

    return ESP_OK;
}

static int web_ota_http_register(const char *uri, httpd_method_t method, esp_err_t (*p_fn)(httpd_req_t *))
{
    httpd_uri_t entry;

    memset(&entry, 0, sizeof(entry));
    entry.uri = uri;
    entry.method = method;
    entry.handler = p_fn;
    entry.user_ctx = NULL;

    if (httpd_register_uri_handler(g_server, &entry) != ESP_OK)
    {
        ESP_LOGE(TAG, "register uri %s failed", uri);
        return -1;
    }

    return 0;
}

static int web_ota_http_schedule_restart(void)
{
    esp_timer_handle_t timer;
    esp_timer_create_args_t args;

    memset(&args, 0, sizeof(args));
    args.callback = web_ota_http_restart_timer;
    args.name = "web_ota_rst";

    if (esp_timer_create(&args, &timer) != ESP_OK)
    {
        ESP_LOGE(TAG, "create restart timer failed");
        return -1;
    }

    if (esp_timer_start_once(timer, (uint64_t)WEB_OTA_HTTP_REBOOT_DELAY_MS * 1000U) != ESP_OK)
    {
        ESP_LOGE(TAG, "start restart timer failed");
        return -1;
    }

    ESP_LOGW(TAG, "restarting in %u ms", (unsigned)WEB_OTA_HTTP_REBOOT_DELAY_MS);
    return 0;
}

static void web_ota_http_restart_timer(void *p_arg)
{
    (void)p_arg;
    esp_restart();
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
