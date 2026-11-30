/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "fct_demo.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "driver/gpio.h"
#include "esp_log.h"

#include "fct.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/
#define TAG                         "FCT_DEMO"

#define FCT_DEMO_TASK_STACK         4096        /* 模拟测试任务栈大小 */
#define FCT_DEMO_TASK_PRIO          5           /* 模拟测试任务优先级 */

#define FCT_DEMO_TICK_MS            20          /* 任务轮询周期 */
#define FCT_DEMO_HB_PERIOD_MS       2000        /* 心跳周期，与协议约定一致 */
#define FCT_DEMO_STEP_GAP_MS        300         /* 一轮测试中相邻报文的间隔 */

#define FCT_DEMO_BUTTON_GPIO        GPIO_NUM_0  /* 板上 BOOT 键 */
#define FCT_DEMO_BUTTON_ACTIVE      0           /* BOOT 键低有效 */
#define FCT_DEMO_BUTTON_DEBOUNCE_MS 30          /* 按键消抖时间 */

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief  一轮模拟测试中的一条 LOG
 */
typedef struct
{
    fct_log_level_t level;
    const char     *text;
} fct_demo_log_t;

/**
 * @brief  一种模拟测试场景
 */
typedef struct
{
    uint8_t               model_type;   /* 本轮使用的 FCT 型号 */
    bool                  ok;           /* true: RESULT OK, false: RESULT NG */
    uint16_t              error_code;   /* OK 固定 0，NG 非 0 */
    const fct_demo_log_t *logs;         /* LOG 列表，可为 NULL */
    uint8_t               log_count;    /* LOG 条数 */
} fct_demo_case_t;

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/
static void fct_demo_button_init(void);
static void fct_demo_button_scan(void);
static void fct_demo_send_hb(void);
static void fct_demo_round_begin(void);
static void fct_demo_round_tick(void);
static void fct_demo_task(void *param);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/* 覆盖上位机的正常测试路径：不同 fctType、无 LOG、全级别 LOG、带逗号文本、
 * 长文本、OK、NG 已知/未知错误码。具体型号和错误码含义由现场定义。 */
static const fct_demo_log_t g_case_ok_logs[] =
{
    { FCT_LOG_INFO,  "power on self test start" },
    { FCT_LOG_INFO,  "measure 3.3V = 3.31, in range" },
    { FCT_LOG_DEBUG, "ambient temperature = 26.5 C" },
    { FCT_LOG_INFO,  "sweep: 3.3V=3.31, 5V=5.02, 12V=12.04, current=0.42A, "
                     "temp=26.5C, fan=0rpm, relay=closed, adc=2048" },
    { FCT_LOG_INFO,  "measure 5V = 5.02, in range" },
};

static const fct_demo_log_t g_case_ok_warn_logs[] =
{
    { FCT_LOG_INFO, "power on self test start" },
    { FCT_LOG_WARN, "fan speed low but within tolerance" },
    { FCT_LOG_INFO, "measure 5V = 5.02, in range" },
};

static const fct_demo_log_t g_case_ng_voltage_12_logs[] =
{
    { FCT_LOG_INFO,  "power on self test start" },
    { FCT_LOG_WARN,  "measure 5V = 4.90, near limit" },
    { FCT_LOG_ERROR, "measure 5V = 4.62, out of range" },
};

static const fct_demo_log_t g_case_ng_voltage_1_logs[] =
{
    { FCT_LOG_INFO,  "power on self test start" },
    { FCT_LOG_INFO,  "measure 3.3V = 2.95" },
    { FCT_LOG_ERROR, "3.3V rail below 3.0V limit" },
};

static const fct_demo_log_t g_case_ng_link_2_logs[] =
{
    { FCT_LOG_INFO,  "power on self test start" },
    { FCT_LOG_WARN,  "waiting fixture handshake" },
    { FCT_LOG_ERROR, "fixture link timeout after 3 retries" },
};

static const fct_demo_log_t g_case_ng_unknown_logs[] =
{
    { FCT_LOG_INFO,  "power on self test start" },
    { FCT_LOG_ERROR, "injected unknown fault, code 65535" },
};

/* OK 与 NG 交替，型号 1、2、3、255 轮流出现，按几次 BOOT 就能把上位机的
 * 正常路径都走一遍：换型号写新型号目录，同型号同 SN 重测追加同一文件 */
static const fct_demo_case_t g_cases[] =
{
    { 1U,   true,  FCT_ERROR_CODE_NONE, g_case_ok_logs,            5 },
    { 2U,   false, 1U,                  g_case_ng_voltage_1_logs,  3 },
    { 1U,   true,  FCT_ERROR_CODE_NONE, NULL,                      0 },
    { 3U,   false, 12U,                 g_case_ng_voltage_12_logs, 3 },
    { 1U,   true,  FCT_ERROR_CODE_NONE, g_case_ok_warn_logs,       3 },
    { 2U,   false, 2U,                  g_case_ng_link_2_logs,     3 },
    { 3U,   true,  FCT_ERROR_CODE_NONE, g_case_ok_warn_logs,       3 },
    { 1U,   false, 65535U,              g_case_ng_unknown_logs,    2 },
    { 255U, true,  FCT_ERROR_CODE_NONE, g_case_ok_warn_logs,       3 },
};

static bool     g_button_raw;
static bool     g_button_stable;
static uint32_t g_button_change_ms;
static bool     g_start_request;
static bool     g_round_active;
static uint32_t g_round_case;
static uint32_t g_round_step;
static uint32_t g_step_ms;
static uint32_t g_now_ms;
static uint32_t g_last_hb_ms;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  启动 FCT 演示
 *
 * @return 0: 成功, -1: fct_init 失败, -2: 任务创建失败
 */
int fct_demo_start(void)
{
    int rc;

    rc = fct_init();
    if (rc != 0)
    {
        ESP_LOGE(TAG, "fct_init failed: %d", rc);
        return -1;
    }

    if (xTaskCreate(fct_demo_task, "fct_demo", FCT_DEMO_TASK_STACK, NULL,
                    FCT_DEMO_TASK_PRIO, NULL) != pdPASS)
    {
        ESP_LOGE(TAG, "create fct demo task failed");
        fct_deinit();
        return -2;
    }

    return 0;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief  配置 BOOT 键 GPIO
 */
static void fct_demo_button_init(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << FCT_DEMO_BUTTON_GPIO),
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    esp_err_t err;

    err = gpio_config(&io_conf);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "gpio_config failed: %d", err);
    }

    /* 上电时已按下的键不算一次新的触发 */
    g_button_raw    = (gpio_get_level(FCT_DEMO_BUTTON_GPIO) == FCT_DEMO_BUTTON_ACTIVE);
    g_button_stable = g_button_raw;
}

/**
 * @brief  扫描 BOOT 键，消抖后在按下沿请求开始一轮测试
 */
static void fct_demo_button_scan(void)
{
    bool raw;

    raw = (gpio_get_level(FCT_DEMO_BUTTON_GPIO) == FCT_DEMO_BUTTON_ACTIVE);

    if (raw != g_button_raw)
    {
        g_button_raw = raw;
        g_button_change_ms = g_now_ms;
    }

    if (raw == g_button_stable ||
        (g_now_ms - g_button_change_ms) < FCT_DEMO_BUTTON_DEBOUNCE_MS)
    {
        return;
    }

    g_button_stable = raw;

    /* 测试进行中不排队，避免一次误按在 END 后补跑一轮 */
    if (g_button_stable && !g_round_active)
    {
        g_start_request = true;
    }
}

/**
 * @brief  发送一条心跳并重置心跳计时
 */
static void fct_demo_send_hb(void)
{
    int ret;

    ret = fct_hb();
    if (ret != 0)
    {
        ESP_LOGE(TAG, "fct_hb failed: %d", ret);
    }

    g_last_hb_ms = g_now_ms;
}

/**
 * @brief  开始一轮测试：切换型号、发送 START，并补一条 TESTING 心跳
 */
static void fct_demo_round_begin(void)
{
    const fct_demo_case_t *item;
    int ret;

    item = &g_cases[g_round_case];

    /* 型号只在轮次之间切换，模拟接不同型号的工装 */
    ret = fct_set_model_type(item->model_type);
    if (ret != 0)
    {
        ESP_LOGE(TAG, "fct_set_model_type failed: %d", ret);
        return;
    }

    ret = fct_start();
    if (ret != 0)
    {
        ESP_LOGE(TAG, "fct_start failed: %d", ret);
        return;
    }

    g_round_active = true;
    g_round_step   = 0;
    g_step_ms      = g_now_ms;

    /* 测试期间也按 2 秒发心跳；这里立即补一条，保证上位机能观察到 TESTING */
    fct_demo_send_hb();

    ESP_LOGI(TAG, "round start, fctType %u, case %u",
             (unsigned int)item->model_type, (unsigned int)g_round_case);
}

/**
 * @brief  按 FCT_DEMO_STEP_GAP_MS 推进当前一轮：LOG* -> RESULT -> END
 */
static void fct_demo_round_tick(void)
{
    const fct_demo_case_t *item;
    int ret;

    if ((g_now_ms - g_step_ms) < FCT_DEMO_STEP_GAP_MS)
    {
        return;
    }

    item = &g_cases[g_round_case];

    if (g_round_step < item->log_count)
    {
        ret = fct_log(item->logs[g_round_step].level,
                      item->logs[g_round_step].text);
        if (ret == 0)
        {
            g_round_step++;
        }
        else
        {
            ESP_LOGE(TAG, "fct_log failed: %d", ret);
        }
    }
    else if (g_round_step == item->log_count)
    {
        ret = fct_result(item->ok ? FCT_RESULT_OK : FCT_RESULT_NG,
                         item->error_code);
        if (ret == 0)
        {
            g_round_step++;
        }
        else
        {
            ESP_LOGE(TAG, "fct_result failed: %d", ret);
        }
    }
    else
    {
        ret = fct_end();
        if (ret == 0)
        {
            g_round_active = false;
            g_round_case   = (g_round_case + 1U) %
                             ((uint32_t)(sizeof(g_cases) / sizeof(g_cases[0])));

            /* END 后补一条 IDLE 心跳，方便上位机立刻看到状态回落 */
            fct_demo_send_hb();

            ESP_LOGI(TAG, "round done: fctType %u %s code=%u",
                     (unsigned int)item->model_type, item->ok ? "OK" : "NG",
                     (unsigned int)item->error_code);
        }
        else
        {
            ESP_LOGE(TAG, "fct_end failed: %d", ret);
        }
    }

    g_step_ms = g_now_ms;
}

/**
 * @brief  FCT 模拟测试任务
 *
 * 空闲时每 2 秒发送 IDLE 心跳；按下 BOOT 键后按预设场景循环执行一轮
 * START -> LOG* -> RESULT -> END，测试期间心跳上报 TESTING。
 *
 * @param  param 未使用
 */
static void fct_demo_task(void *param)
{
    (void)param;

    fct_demo_button_init();
    fct_demo_send_hb();

    for (;;)
    {
        vTaskDelay(pdMS_TO_TICKS(FCT_DEMO_TICK_MS));
        g_now_ms += FCT_DEMO_TICK_MS;

        fct_demo_button_scan();

        if (!g_round_active)
        {
            if (g_start_request)
            {
                g_start_request = false;
                fct_demo_round_begin();
            }
        }
        else
        {
            fct_demo_round_tick();
        }

        if ((g_now_ms - g_last_hb_ms) >= FCT_DEMO_HB_PERIOD_MS)
        {
            fct_demo_send_hb();
        }
    }
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
