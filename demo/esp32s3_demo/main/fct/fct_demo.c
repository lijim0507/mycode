/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "fct_demo.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "driver/gpio.h"
#include "esp_log.h"

#include "os/os_task.h"
#include "os/os_time.h"

#include "fct.h"

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/
#define TAG                         "FCT_DEMO"

#define FCT_DEMO_STATION            1U          /* 单工位工装固定使用工位 1 */

#define FCT_DEMO_TASK_STACK         4096        /* 任务栈大小 */
#define FCT_DEMO_TASK_PRIO          5           /* 任务优先级 */

#define FCT_DEMO_KEY_PERIOD_MS      20          /* 按键扫描任务周期 */

#define FCT_DEMO_BUTTON_GPIO        GPIO_NUM_0  /* 板上 BOOT 键 */
#define FCT_DEMO_BUTTON_ACTIVE      0           /* BOOT 键低有效 */
#define FCT_DEMO_BUTTON_DEBOUNCE_MS 30          /* 按键消抖时间 */

#define FCT_DEMO_STEP_UNIT          100U        /* 扩展字段 step 每次递增的步长 */

/* 模拟整机 SN，用于演示工装上报 SN 和 SN 变化清空终值 */
#define FCT_DEMO_SN_A               "XHE-01BGA26110200005"
#define FCT_DEMO_SN_B               "XHE-01BGA26110200018"
#define FCT_DEMO_SN_C               "XHE-01BGA26110200021"

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief  一轮模拟测试中的一条 LOG
 */
typedef struct
{
    fct_log_level_t level;  /* 协议级别 I/W/E/D */
    const char     *text;   /* LOG 文本，可为空串 */
} fct_demo_log_t;

/**
 * @brief  一种模拟测试场景
 */
typedef struct
{
    const char           *sn;           /* 本轮上报的 SN；NULL 表示 sn=- */
    bool                  has_result;   /* false: 模拟中止，res 保持 NONE */
    uint16_t              error_code;   /* 0: OK，非 0: NG */
    const fct_demo_log_t *logs;         /* LOG 列表，可为 NULL */
    uint8_t               log_count;    /* LOG 条数 */
} fct_demo_case_t;

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/
static void fct_demo_button_init(void);
static void fct_demo_button_scan(void);
static void fct_demo_set_step(uint32_t step);
static int  fct_demo_round_begin(void);
static void fct_demo_round_step(void);
static void fct_demo_button_task(void *param);
static void fct_demo_snap_task(void *param);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/* OK 轮次：覆盖 INFO / DEBUG、带逗号文本和长文本 */
static const fct_demo_log_t g_case_ok_logs[] =
{
    { FCT_LOG_INFO,  "power on self test start" },
    { FCT_LOG_INFO,  "measure 3.3V = 3.31, in range" },
    { FCT_LOG_DEBUG, "ambient temperature = 26.5 C" },
    { FCT_LOG_INFO,  "sweep: 3.3V=3.31, 5V=5.02, 12V=12.04, current=0.42A, "
                     "temp=26.5C, fan=0rpm, relay=closed, adc=2048" },
};

/* OK 轮次：含一条 WARN */
static const fct_demo_log_t g_case_ok_warn_logs[] =
{
    { FCT_LOG_INFO, "power on self test start" },
    { FCT_LOG_WARN, "fan speed low but within tolerance" },
    { FCT_LOG_INFO, "measure 5V = 5.02, in range" },
};

/* NG 轮次：模拟电压超限 */
static const fct_demo_log_t g_case_ng_voltage_logs[] =
{
    { FCT_LOG_INFO,  "power on self test start" },
    { FCT_LOG_WARN,  "measure 5V = 4.90, near limit" },
    { FCT_LOG_ERROR, "measure 5V = 4.62, out of range" },
};

/* NG 轮次：模拟治具通信超时 */
static const fct_demo_log_t g_case_ng_link_logs[] =
{
    { FCT_LOG_INFO,  "power on self test start" },
    { FCT_LOG_WARN,  "waiting fixture handshake" },
    { FCT_LOG_ERROR, "fixture link timeout after 3 retries" },
};

/* NG 轮次：模拟未知故障码 65535 */
static const fct_demo_log_t g_case_ng_unknown_logs[] =
{
    { FCT_LOG_INFO,  "power on self test start" },
    { FCT_LOG_ERROR, "injected unknown fault, code 65535" },
};

/* 中止轮次：不产生终值，res 保持 NONE */
static const fct_demo_log_t g_case_abort_logs[] =
{
    { FCT_LOG_INFO, "power on self test start" },
    { FCT_LOG_WARN, "operator stopped the test, no verdict" },
};

/* 按 BOOT 键依次循环，覆盖有/无工装 SN、有/无 LOG、全级别 LOG、
 * OK / NG 已知和未知错误码、中止轮次等正常路径 */
static const fct_demo_case_t g_cases[] =
{
    { FCT_DEMO_SN_A, true,  FCT_ERROR_CODE_NONE, g_case_ok_logs,       4 },
    { FCT_DEMO_SN_B, true,  12U,                 g_case_ng_voltage_logs, 3 },
    { NULL,          true,  FCT_ERROR_CODE_NONE, NULL,                 0 },
    { FCT_DEMO_SN_C, true,  1042U,               g_case_ng_link_logs,  3 },
    { FCT_DEMO_SN_C, true,  65535U,              g_case_ng_unknown_logs, 2 },
    { NULL,          false, FCT_ERROR_CODE_NONE, g_case_abort_logs,    2 },
    { FCT_DEMO_SN_A, true,  FCT_ERROR_CODE_NONE, g_case_ok_warn_logs,  3 },
    { FCT_DEMO_SN_B, true,  1U,                  g_case_ng_voltage_logs, 3 },
};

static bool          g_button_raw;          /* 按键原始状态，true 表示按下 */
static bool          g_button_stable;       /* 消抖后的稳定状态 */
static uint32_t      g_button_change_ms;    /* 原始状态最近一次变化的时刻 */
static volatile bool g_start_request;       /* 按键任务置位，快照任务消费 */
static bool          g_window_wait_logged;  /* 已提示等待终值窗口，避免刷屏 */
static volatile bool g_round_active;        /* 快照任务维护，按键任务只读 */
static bool          g_round_result_sent;   /* 本轮是否已发送终值 */
static uint32_t      g_round_case;          /* 当前场景下标 */
static uint32_t      g_round_step;          /* 本轮已完成的动作数 */
static uint32_t      g_now_ms;              /* 按键任务的本地毫秒节拍，仅用于消抖 */
static bool          g_process_error;       /* 上次 process 是否失败，用于日志去重 */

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

    /* 按键任务独立高频扫描，避免快照周期下按键响应迟钝；它不调用 fct_xxx */
    os_task_config_t key_task_cfg = {
        .name = "fct_key",
        .entry = fct_demo_button_task,
        .arg = NULL,
        .stack_size = FCT_DEMO_TASK_STACK,
        .priority = FCT_DEMO_TASK_PRIO,
    };
    if (os_task_create(&key_task_cfg) != EF_OK)
    {
        ESP_LOGE(TAG, "create fct key task failed");
        fct_deinit();
        return -2;
    }

    /* 快照任务按 FCT_SNAP_PERIOD_MS 调用 fct_process()，同时逐步推进模拟测试 */
    os_task_config_t snap_task_cfg = {
        .name = "fct_snap",
        .entry = fct_demo_snap_task,
        .arg = NULL,
        .stack_size = FCT_DEMO_TASK_STACK,
        .priority = FCT_DEMO_TASK_PRIO,
    };
    if (os_task_create(&snap_task_cfg) != EF_OK)
    {
        ESP_LOGE(TAG, "create fct snap task failed");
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

    /* 电平变化时重新开始消抖计时 */
    if (raw != g_button_raw)
    {
        g_button_raw = raw;
        g_button_change_ms = g_now_ms;
    }

    /* 状态未稳定或仍在抖动窗口内 */
    if (raw == g_button_stable ||
        (g_now_ms - g_button_change_ms) < FCT_DEMO_BUTTON_DEBOUNCE_MS)
    {
        return;
    }

    /* 确认电平稳定，后续只在按下沿触发 */
    g_button_stable = raw;

    if (!g_button_stable)
    {
        return;
    }

    /* 轮次进行中直接忽略，不排队，避免一次误按在结束后补跑一轮 */
    if (g_round_active)
    {
        ESP_LOGW(TAG, "press ignored: round in progress");
        return;
    }

    g_start_request = true;
}

/**
 * @brief  更新扩展字段 step，模拟进度展示
 *
 * @param  step 进度计数
 */
static void fct_demo_set_step(uint32_t step)
{
    char value[12];
    int  ret;

    snprintf(value, sizeof(value), "%lu", (unsigned long)step);

    ret = fct_set_ext(FCT_DEMO_STATION, "step", value);
    if (ret != 0)
    {
        ESP_LOGE(TAG, "fct_set_ext step failed: %d", ret);
    }
}

/**
 * @brief  开始一轮测试：设置 SN、进入 TESTING、清空扩展字段
 *
 * @return 0: 成功, -3: 上一轮终值可见窗口未满足，调用方稍后重试,
 *         其它: 失败，调用方放弃
 */
static int fct_demo_round_begin(void)
{
    const fct_demo_case_t *item;
    int ret;

    item = &g_cases[g_round_case];

    /* 工装有扫码枪时上报真实 SN；没有时上报 -，由上位机绑定录入的 SN */
    ret = fct_set_sn(FCT_DEMO_STATION, item->sn);
    if (ret != 0)
    {
        return ret;
    }

    ret = fct_start(FCT_DEMO_STATION);
    if (ret != 0)
    {
        return ret;
    }

    /* 初始化本轮进度，清掉上一轮遗留的展示字段 */
    g_round_active      = true;
    g_round_result_sent = false;
    g_round_step        = 0;

    fct_clear_ext(FCT_DEMO_STATION);
    fct_demo_set_step(0);

    ESP_LOGI(TAG, "round start, case %u, sn=%s",
             (unsigned int)g_round_case, (item->sn != NULL) ? item->sn : "-");

    return 0;
}

/**
 * @brief  推进当前一轮的一步：LOG* -> 终值（可选）-> IDLE
 *
 * 每次调用只做一个动作，由快照任务的 FCT_SNAP_PERIOD_MS 节拍驱动，
 * 因此每一步动作都对应一帧快照：开始后先有 TESTING 快照，才会有 LOG。
 */
static void fct_demo_round_step(void)
{
    const fct_demo_case_t *item;
    int                    ret;

    item = &g_cases[g_round_case];

    /* 第一阶段：按顺序发 LOG，并同步进度字段 */
    if (g_round_step < item->log_count)
    {
        fct_demo_set_step((g_round_step + 1U) * FCT_DEMO_STEP_UNIT);

        ret = fct_log(FCT_DEMO_STATION, item->logs[g_round_step].level,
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
    else if (item->has_result && !g_round_result_sent)
    {
        /* 第二阶段：LOG 发完且本轮需要判定时上报终值 */
        ret = fct_result(FCT_DEMO_STATION,
                         (item->error_code == FCT_ERROR_CODE_NONE) ?
                         FCT_RESULT_OK : FCT_RESULT_NG,
                         item->error_code);
        if (ret == 0)
        {
            g_round_result_sent = true;
            ESP_LOGI(TAG, "terminal: %s code=%u",
                     (item->error_code == FCT_ERROR_CODE_NONE) ? "OK" : "NG",
                     (unsigned int)item->error_code);
        }
        else
        {
            ESP_LOGE(TAG, "fct_result failed: %d", ret);
        }
    }
    else
    {
        /* 第三阶段：结束本轮，切到下一个场景 */
        ret = fct_end(FCT_DEMO_STATION);
        if (ret == 0)
        {
            g_round_active = false;
            g_round_case   = (g_round_case + 1U) %
                             ((uint32_t)(sizeof(g_cases) / sizeof(g_cases[0])));

            /* 进度类扩展字段只在本轮有效，结束后清掉，终值按协议继续保留 */
            fct_clear_ext(FCT_DEMO_STATION);

            ESP_LOGI(TAG, "round done: %s code=%u",
                     item->has_result ?
                     ((item->error_code == FCT_ERROR_CODE_NONE) ? "OK" : "NG") :
                     "NONE (abort)",
                     (unsigned int)item->error_code);
        }
        else
        {
            ESP_LOGE(TAG, "fct_end failed: %d", ret);
        }
    }
}

/**
 * @brief  BOOT 键扫描任务
 *
 * 以 FCT_DEMO_KEY_PERIOD_MS 高频扫描按键，只负责置位开始请求，
 * 不调用任何 fct_xxx() 接口。
 *
 * @param  param 未使用
 */
static void fct_demo_button_task(void *param)
{
    (void)param;

    fct_demo_button_init();

    for (;;)
    {
        os_time_delay_ms(FCT_DEMO_KEY_PERIOD_MS);
        g_now_ms += FCT_DEMO_KEY_PERIOD_MS;

        fct_demo_button_scan();
    }
}

/**
 * @brief  快照任务
 *
 * 按模块配置的 FCT_SNAP_PERIOD_MS（协议默认每秒一条）调用 fct_process()，
 * 发送节奏完全由任务周期决定。每个节拍先推进一个测试动作（开始 / 一条
 * LOG / 终值 / 结束），再发快照，保证状态变化出现在紧随其后的快照里。
 * 终值由模块保留，后续快照持续重复上报，直到 SN 变化或下一轮开始。
 *
 * @param  param 未使用
 */
static void fct_demo_snap_task(void *param)
{
    int ret;

    (void)param;

    for (;;)
    {
        os_time_delay_ms(FCT_SNAP_PERIOD_MS);

        /* 先推进一个动作 */
        if (g_round_active)
        {
            /* 轮次进行中丢弃残留的开始请求：按键与轮次开始竞争时可能在
             * 置忙之后才置位，这里每拍清掉，保证一次按键最多触发一轮 */
            g_start_request = false;
            fct_demo_round_step();
        }
        else if (g_start_request)
        {
            ret = fct_demo_round_begin();
            if (ret == 0)
            {
                g_start_request      = false;
                g_window_wait_logged = false;
            }
            else if (ret == -3)
            {
                /* 上一轮终值可见窗口未满足，下个节拍再试 */
                if (!g_window_wait_logged)
                {
                    ESP_LOGW(TAG, "wait for result visible window");
                    g_window_wait_logged = true;
                }
            }
            else
            {
                ESP_LOGE(TAG, "round begin failed: %d", ret);
                g_start_request = false;
            }
        }

        /* 再发快照，让动作结果体现在本帧 */
        ret = fct_process();
        if (ret != 0 && !g_process_error)
        {
            /* 只在失败状态变化时打日志，避免每周期刷屏 */
            ESP_LOGE(TAG, "fct_process failed: %d", ret);
        }
        g_process_error = (ret != 0);
    }
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
