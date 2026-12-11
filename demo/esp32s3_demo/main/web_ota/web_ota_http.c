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

#include "web_ota_slot.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/** @brief 执行 OTA 后延时多久重启（ms）：留出时间把 HTTP 响应发完。 */
#define WEB_OTA_HTTP_REBOOT_DELAY_MS    (1000)

/** @brief 状态 JSON 缓冲长度。 */
#define WEB_OTA_HTTP_JSON_MAX           (512)

/** @brief 允许的最大上传字节数（4 MB），挡住异常请求。 */
#define WEB_OTA_HTTP_BODY_MAX           (4U * 1024U * 1024U)

/* URI 按"操作"命名，一个操作一个处理函数；页面里的 XHR 与这里一一对应。
 * 加新操作 = 加一个处理函数 + 加一条 register，不改对外头文件。 */
#define WEB_OTA_HTTP_URI_PAGE           "/"             /**< 打开 OTA 页 */
#define WEB_OTA_HTTP_URI_PAGE_ALT       "/ota"          /**< 同上（别名，便于直接输入地址） */
#define WEB_OTA_HTTP_URI_STATUS         "/api/status"   /**< 查询升级状态 */
#define WEB_OTA_HTTP_URI_UPLOAD         "/api/upload"   /**< 上传固件镜像 */
#define WEB_OTA_HTTP_URI_OTA            "/api/ota"      /**< 执行 OTA：切启动槽并按需重启 */

/** @brief 路由条数（= httpd_config_t.max_uri_handlers）。 */
#define WEB_OTA_HTTP_ROUTE_COUNT        (5)

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/

/* ── 操作处理函数：一个操作一个 ── */

/**
 * @brief `GET /` 与 `GET /ota`：返回内嵌页面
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
 * @brief `POST /api/upload`：按 Content-Length 流式接收镜像并写入非运行槽
 *
 * @param p_req HTTP 请求
 * @return esp_err_t
 */
static esp_err_t web_ota_http_upload_post(httpd_req_t *p_req);

/**
 * @brief `POST /api/ota`：切换启动槽，必要时延时重启
 *
 * @param p_req HTTP 请求
 * @return esp_err_t
 */
static esp_err_t web_ota_http_ota_post(httpd_req_t *p_req);

/* ── 路由与工具 ── */

/**
 * @brief 按操作分区注册全部路由
 *
 * @return 0 成功，-1 任一条注册失败
 */
static int web_ota_http_register_all(void);

/**
 * @brief 注册一条 URI 路由
 *
 * @param p_uri  URI 文本
 * @param method HTTP 方法
 * @param p_fn   处理函数
 * @return 0 成功，非 0 失败
 */
static int web_ota_http_register(const char *p_uri, httpd_method_t method, esp_err_t (*p_fn)(httpd_req_t *));

/**
 * @brief 组装状态 JSON
 *
 * @param p_buf 输出缓冲
 * @param size  缓冲字节数
 */
static void web_ota_http_status_json(char *p_buf, uint32_t size);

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

/** @brief 执行 OTA 后是否自动重启。 */
static bool g_reboot_after_apply;

/** @brief 允许的镜像工程名；空串 = 不校验。 */
static char g_expected_project[WEB_OTA_TEXT_MAX];

/** @brief 上传会话状态（唯一写者是 httpd 任务）。 */
static web_ota_state_t g_state;

/** @brief 本次上传已接收字节数。 */
static uint32_t g_received;

/** @brief 本次上传声明总字节数。 */
static uint32_t g_total;

/** @brief 已暂存镜像的信息。 */
static web_ota_slot_info_t g_info;

/** @brief 接收缓冲（单会话、httpd 任务串行使用）。 */
static char g_recv_buf[WEB_OTA_CHUNK_SIZE];

/** @brief 状态 JSON 缓冲（httpd 任务串行使用，避免占任务栈）。 */
static char g_json[WEB_OTA_HTTP_JSON_MAX];

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

int web_ota_http_start(uint16_t port, const char *p_project, bool reboot_after_apply)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    esp_err_t ret;

    if (g_server != NULL)
    {
        return 0;
    }

    memset(g_expected_project, 0, sizeof(g_expected_project));
    if ((p_project != NULL) && (p_project[0] != '\0'))
    {
        strncpy(g_expected_project, p_project, sizeof(g_expected_project) - 1U);
    }

    g_reboot_after_apply = reboot_after_apply;
    g_state = WEB_OTA_STATE_IDLE;
    g_received = 0U;
    g_total = 0U;
    memset(&g_info, 0, sizeof(g_info));

    config.server_port = (port == 0U) ? WEB_OTA_DEFAULT_PORT : port;
    config.max_uri_handlers = WEB_OTA_HTTP_ROUTE_COUNT;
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
        return -2;
    }

    if (web_ota_http_register_all() != 0)
    {
        (void)httpd_stop(g_server);
        g_server = NULL;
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
    ESP_LOGI(TAG, "http server stopped");
}

int web_ota_http_apply(void)
{
    if (g_state != WEB_OTA_STATE_STAGED)
    {
        ESP_LOGW(TAG, "apply rejected: no staged image");
        return -1;
    }

    if (web_ota_slot_apply() != 0)
    {
        return -2;
    }

    /* 已切换启动槽：复位后新固件生效，本状态机回到空闲 */
    g_state = WEB_OTA_STATE_IDLE;
    g_received = 0U;
    g_total = 0U;
    return 0;
}

void web_ota_http_get_status(web_ota_status_t *out)
{
    if (out == NULL)
    {
        return;
    }

    memset(out, 0, sizeof(*out));
    out->state = g_state;
    out->received = g_received;
    out->total = g_total;

    strncpy(out->running_version, web_ota_slot_running_version(), sizeof(out->running_version) - 1U);
    strncpy(out->new_version, g_info.version, sizeof(out->new_version) - 1U);
    strncpy(out->project, g_info.project, sizeof(out->project) - 1U);
    strncpy(out->partition, g_info.partition, sizeof(out->partition) - 1U);
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/* ════════════════════════════════════════════════════════════════════════ */
/*  操作一：打开 OTA 页                                                     */
/* ════════════════════════════════════════════════════════════════════════ */

static esp_err_t web_ota_http_page_get(httpd_req_t *p_req)
{
    const uint32_t len = (uint32_t)(ota_page_html_end - ota_page_html_start);

    (void)httpd_resp_set_type(p_req, "text/html");
    return httpd_resp_send(p_req, (const char *)ota_page_html_start, (ssize_t)len);
}

/* ════════════════════════════════════════════════════════════════════════ */
/*  操作二：查询升级状态                                                    */
/* ════════════════════════════════════════════════════════════════════════ */

static esp_err_t web_ota_http_status_get(httpd_req_t *p_req)
{
    web_ota_http_status_json(g_json, sizeof(g_json));
    (void)httpd_resp_set_type(p_req, "application/json");
    return httpd_resp_sendstr(p_req, g_json);
}

static void web_ota_http_status_json(char *p_buf, uint32_t size)
{
    if ((p_buf == NULL) || (size == 0U))
    {
        return;
    }

    (void)snprintf(p_buf, size,
                   "{\"state\":%u,\"received\":%u,\"total\":%u,\"running\":\"%s\",\"new\":\"%s\","
                   "\"project\":\"%s\",\"partition\":\"%s\"}",
                   (unsigned)g_state, (unsigned)g_received, (unsigned)g_total, web_ota_slot_running_version(),
                   g_info.version, g_info.project, g_info.partition);
}

/* ════════════════════════════════════════════════════════════════════════ */
/*  操作三：上传固件镜像                                                    */
/* ════════════════════════════════════════════════════════════════════════ */

static esp_err_t web_ota_http_upload_post(httpd_req_t *p_req)
{
    int32_t remaining;
    esp_err_t ret = ESP_OK;

    if ((p_req->content_len <= 0) || ((uint32_t)p_req->content_len > WEB_OTA_HTTP_BODY_MAX))
    {
        return httpd_resp_send_err(p_req, HTTPD_400_BAD_REQUEST, "invalid content length");
    }

    if (g_state == WEB_OTA_STATE_RECEIVING)
    {
        return httpd_resp_send_err(p_req, HTTPD_409_CONFLICT, "another upload is in progress");
    }

    if (web_ota_slot_open((uint32_t)p_req->content_len) != 0)
    {
        g_state = WEB_OTA_STATE_ERROR;
        return httpd_resp_send_err(p_req, HTTPD_409_CONFLICT, "cannot open update partition");
    }

    memset(&g_info, 0, sizeof(g_info));
    g_received = 0U;
    g_total = (uint32_t)p_req->content_len;
    g_state = WEB_OTA_STATE_RECEIVING;
    ESP_LOGI(TAG, "upload accepted: %u bytes", (unsigned)g_total);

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
            ESP_LOGW(TAG, "client disconnected at %u/%u", (unsigned)(g_total - remaining), (unsigned)g_total);
            ret = ESP_FAIL;
            break;
        }
        if (web_ota_slot_write(g_recv_buf, (uint32_t)got) != 0)
        {
            ESP_LOGE(TAG, "write rejected at %u/%u", (unsigned)(g_total - remaining), (unsigned)g_total);
            ret = ESP_FAIL;
            break;
        }

        g_received += (uint32_t)got;
        remaining -= got;
    }

    if (ret != ESP_OK)
    {
        web_ota_slot_abort();
        g_state = WEB_OTA_STATE_IDLE;
        g_received = 0U;
        g_total = 0U;
        return httpd_resp_send_err(p_req, HTTPD_500_INTERNAL_SERVER_ERROR, "upload aborted");
    }

    if (web_ota_slot_finish(g_expected_project, &g_info) != 0)
    {
        /* 镜像格式非法或工程名不匹配：旧固件仍然完好 */
        g_state = WEB_OTA_STATE_ERROR;
        g_received = 0U;
        g_total = 0U;
        return httpd_resp_send_err(p_req, HTTPD_400_BAD_REQUEST, "image rejected");
    }

    g_state = WEB_OTA_STATE_STAGED;
    ESP_LOGI(TAG, "staged: project=%s version=%s partition=%s (waiting for ota)", g_info.project, g_info.version,
             g_info.partition);

    (void)httpd_resp_set_type(p_req, "application/json");
    return httpd_resp_sendstr(p_req, "{\"ok\":1}");
}

/* ════════════════════════════════════════════════════════════════════════ */
/*  操作四：执行 OTA（切启动槽 + 可选重启）                                 */
/* ════════════════════════════════════════════════════════════════════════ */

static esp_err_t web_ota_http_ota_post(httpd_req_t *p_req)
{
    char json[64];

    if (web_ota_http_apply() != 0)
    {
        return httpd_resp_send_err(p_req, HTTPD_409_CONFLICT, "no staged image");
    }

    (void)snprintf(json, sizeof(json), "{\"ok\":1,\"reboot\":%d}", (g_reboot_after_apply) ? 1 : 0);
    (void)httpd_resp_set_type(p_req, "application/json");
    (void)httpd_resp_sendstr(p_req, json);

    /* 先把响应发出去，再延时重启：否则浏览器只会看到连接中断 */
    if (g_reboot_after_apply)
    {
        (void)web_ota_http_schedule_restart();
    }

    return ESP_OK;
}

/* ════════════════════════════════════════════════════════════════════════ */
/*  路由注册与重启定时器                                                    */
/* ════════════════════════════════════════════════════════════════════════ */

static int web_ota_http_register_all(void)
{
    /* 页面：打开 OTA 页 */
    if ((web_ota_http_register(WEB_OTA_HTTP_URI_PAGE, HTTP_GET, web_ota_http_page_get) != 0) ||
        (web_ota_http_register(WEB_OTA_HTTP_URI_PAGE_ALT, HTTP_GET, web_ota_http_page_get) != 0))
    {
        return -1;
    }

    /* 查询：升级状态 */
    if (web_ota_http_register(WEB_OTA_HTTP_URI_STATUS, HTTP_GET, web_ota_http_status_get) != 0)
    {
        return -1;
    }

    /* 上传：固件镜像 */
    if (web_ota_http_register(WEB_OTA_HTTP_URI_UPLOAD, HTTP_POST, web_ota_http_upload_post) != 0)
    {
        return -1;
    }

    /* 执行：切启动槽 */
    if (web_ota_http_register(WEB_OTA_HTTP_URI_OTA, HTTP_POST, web_ota_http_ota_post) != 0)
    {
        return -1;
    }

    return 0;
}

static int web_ota_http_register(const char *p_uri, httpd_method_t method, esp_err_t (*p_fn)(httpd_req_t *))
{
    httpd_uri_t entry;

    memset(&entry, 0, sizeof(entry));
    entry.uri = p_uri;
    entry.method = method;
    entry.handler = p_fn;
    entry.user_ctx = NULL;

    if (httpd_register_uri_handler(g_server, &entry) != ESP_OK)
    {
        ESP_LOGE(TAG, "register uri %s failed", p_uri);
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
