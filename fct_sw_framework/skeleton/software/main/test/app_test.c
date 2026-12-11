/**
 * @file app_test.c
 * @brief FCT 流程骨架：空闲/测试两个模式 + 测试阶段序列 + 结果态。
 *
 * 本文件是从骨架复制后需要改写的主体：只换 g_stages[] 里的阶段内容（每个阶段
 * 一次完整测试、阻塞执行、返回 bool），阶段推进、结果态和结果输出保持不变。
 *
 * 一轮流程：
 *   IDLE --操作键--> TEST：run_enter 复位本轮到第 0 个阶段
 *        → 依次执行 g_stages[]，任一阶段返回 false 即停止
 *        → 结果态：灯态由本工装决定，等操作键
 *   TEST --操作键--> IDLE：run_exit 输出本轮结果（两线 + #FCT）
 */
#include <stdbool.h>
#include <stdint.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "common/board.h"
#include "fct/app_fct.h"

#include "drv_key.h"
#include "drv_led.h"
#include "drv_line_sig.h"

#include "app_test.h"

/** 本文件日志标签 */
static const char *g_tag = "app_test";

/** 任务节拍，单位：毫秒；按键消抖按这个周期采样 */
#define APP_TEST_TICK_MS 10U

/** TODO 阶段占位时长，单位：毫秒 */
#define APP_TEST_STAGE_TODO_MS 100U

/** NG 码：操作员目检判 NG，落在协议 §4.4 的工装/流程码 1~99 */
#define APP_TEST_NG_CODE_MANUAL 1U
/** NG 码：操作员中止本轮 */
#define APP_TEST_NG_CODE_ABORT 4U

/* ===== 模式：只有空闲和测试两个 ===== */
typedef enum
{
    APP_TEST_MODE_IDLE = 0, /* 空闲：等操作键开轮，两线保持上一轮结论 */
    APP_TEST_MODE_TEST,     /* 测试：按阶段表跑测试，结束后进结果态等操作键 */
    APP_TEST_MODE_COUNT,
} app_test_mode_id_t;

/* ===== 局部函数声明 ===== */
static bool app_test_stage_todo(void);

static void app_test_idle_enter(void);
static void app_test_idle_main(void);
static void app_test_idle_exit(void);
static void app_test_run_enter(void);
static void app_test_run_main(void);
static void app_test_run_exit(void);

static uint8_t app_test_transition(void);
static void app_test_apply_switch(uint8_t next);
static uint8_t app_test_advance(uint8_t step, bool pass);

/* ===== 测试阶段表：按执行顺序排列，每项一次完整测试 =====
 * 复制骨架后把 TODO 阶段换成自己的测试项，例如电源 → 外设 → 通讯：
 *   { .run = app_test_stage_power, .name = "power", .ng_code = 1U },
 *   { .run = app_test_stage_comm,  .name = "comm",  .ng_code = 3U },
 */
static const app_test_stage_t g_stages[] =
{
    { .run = app_test_stage_todo, .name = "todo", .ng_code = APP_TEST_NG_CODE_MANUAL },
};

/** 阶段数量；g_step == 本值表示阶段已跑完或已失败 */
#define APP_TEST_STAGE_COUNT (sizeof(g_stages) / sizeof(g_stages[0U]))

/* ===== 模式表 ===== */
static const app_test_mode_t g_modes[APP_TEST_MODE_COUNT] =
{
    [APP_TEST_MODE_IDLE] = {
        .enter = app_test_idle_enter,
        .main  = app_test_idle_main,
        .exit  = app_test_idle_exit,
    },
    [APP_TEST_MODE_TEST] = {
        .enter = app_test_run_enter,
        .main  = app_test_run_main,
        .exit  = app_test_run_exit,
    },
};

static uint8_t g_mode = APP_TEST_MODE_IDLE; /* 当前模式 */
static uint8_t g_step;                      /* 当前测试阶段下标 */
static bool g_round_ok;                     /* 本轮结论，true = 全部阶段通过 */
static uint16_t g_ng_code;                  /* 本轮 NG 码，0 = 取阶段表默认码 */
static bool g_abort_now;                    /* 操作员中止，本轮当拍结束 */
static bool g_fct_ready;                    /* 上位机上报是否可用，初始化失败时关闭 */

/**
 * @brief 本工装 FCT 流程任务入口。
 *
 * @param p_arg 任务参数，当前未使用。
 */
void app_test_task(void *p_arg)
{
    (void)p_arg;

    if ((drv_key_init() != 0) || (drv_line_sig_init() != 0) || (drv_led_init() != 0))
    {
        ESP_LOGE(g_tag, "peripheral init failed");
        vTaskDelete(NULL);
        return;
    }

    /* 上电先灯灭、两线回 H,H */
    drv_led_clear();
    drv_line_sig_set_idle();

    /* 上位机上报是旁路：串口起不来也要能用产线两线判定 */
    if (app_fct_init() != 0)
    {
        ESP_LOGW(g_tag, "fct report disabled: init failed");
    }
    else
    {
        g_fct_ready = true;
    }

    /* 补上初始模式的 enter，之后每次进入都由切换流程负责 */
    g_modes[g_mode].enter();

    for (;;)
    {
        app_test_poll();
        vTaskDelay(pdMS_TO_TICKS(APP_TEST_TICK_MS));
    }
}

/**
 * @brief 推进一拍流程。
 *
 * 按键只在"任务每拍都会转回来"的状态下由这里采样：空闲态等开轮、测试态的结果态
 * 等结束键。阻塞阶段在自己的循环里采样，不在这里重复 poll。
 */
void app_test_poll(void)
{
    if ((g_mode == APP_TEST_MODE_IDLE) || (g_step >= APP_TEST_STAGE_COUNT))
    {
        drv_key_poll();
    }

    g_modes[g_mode].main();                       /* 模式只干活 */
    app_test_apply_switch(app_test_transition()); /* 唯一的决策点 */
}

/**
 * @brief 唯一的模式切换决策点。
 *
 * @return 下一个模式；返回当前模式表示不切。
 */
static uint8_t app_test_transition(void)
{
    switch (g_mode)
    {
    case APP_TEST_MODE_IDLE:
        /* 没按键：继续等 */
        if (!drv_key_rising(DRV_KEY_ID_OP))
        {
            return APP_TEST_MODE_IDLE;
        }

        /* 按键了但上报侧拒绝开轮：留在空闲等下一次按键 */
        if (g_fct_ready && (app_fct_start() != 0))
        {
            ESP_LOGW(g_tag, "fct round not ready, stay idle");
            return APP_TEST_MODE_IDLE;
        }

        return APP_TEST_MODE_TEST;

    case APP_TEST_MODE_TEST:
        /* 中止：当拍结束本轮，不等第二次按键 */
        if (g_abort_now)
        {
            return APP_TEST_MODE_IDLE;
        }

        /* 结果态按结束键：结束本轮，结果在 run_exit 输出 */
        return drv_key_rising(DRV_KEY_ID_OP) ? APP_TEST_MODE_IDLE : APP_TEST_MODE_TEST;

    default:
        /* 模式号异常：留在原地 */
        return g_mode;
    }
}

/**
 * @brief 目标模式与当前不同时执行一次 exit -> enter。
 *
 * @param next 目标模式
 */
static void app_test_apply_switch(uint8_t next)
{
    if ((next >= (uint8_t)APP_TEST_MODE_COUNT) || (next == g_mode))
    {
        /* 目标越界或原地不动：都不切，避免模式号写错时数组越界 */
        return;
    }

    g_modes[g_mode].exit();
    g_mode = next;
    g_modes[g_mode].enter();
}

/**
 * @brief 进入空闲模式。
 *
 * 上一轮结论要继续保持在产线两线上，直到下一轮开轮才撤销，所以本函数不清产线信号。
 */
static void app_test_idle_enter(void)
{
    ESP_LOGI(g_tag, "mode=IDLE");
}

/**
 * @brief 空闲模式每拍动作：无，等操作键由 app_test_transition() 处理。
 */
static void app_test_idle_main(void)
{
}

/**
 * @brief 离开空闲模式：无，开轮动作放在 app_test_run_enter() 里。
 */
static void app_test_idle_exit(void)
{
}

/**
 * @brief 进入测试模式：只复位本轮状态，不跑任何测试。
 */
static void app_test_run_enter(void)
{
    g_step = 0U;
    g_round_ok = true;
    g_ng_code = 0U;
    g_abort_now = false;

    /* 产线两线回 H,H：上一轮结论到此为止，后面读到的一定是本轮的 */
    drv_line_sig_set_idle();
    drv_led_clear();

    ESP_LOGI(g_tag, "mode=TEST, %u stage(s)", (unsigned)APP_TEST_STAGE_COUNT);

    if (g_fct_ready)
    {
        (void)app_fct_log(APP_FCT_LOG_LEVEL_INFO, "round start");
    }
}

/**
 * @brief 测试模式每拍动作：跑一个阶段，或在结果态等结束键。
 *
 * 阶段可以阻塞；阻塞期间按键由阶段自己采样，任务节拍暂停。
 */
static void app_test_run_main(void)
{
    bool pass;

    if (g_step < APP_TEST_STAGE_COUNT)
    {
        ESP_LOGI(g_tag, "stage=%s start", g_stages[g_step].name);

        pass = g_stages[g_step].run();
        g_step = app_test_advance(g_step, pass);
        return;
    }

    /* 结果态：阶段已跑完或已失败，灯态由工装决定，等操作键终结测试态 */
}

/**
 * @brief 离开测试模式：输出本轮结果到产线两线和上位机。
 *
 * 结论在这里定格并保持到下一轮 app_test_run_enter()，产线系统在空闲态读取。
 */
static void app_test_run_exit(void)
{
    const bool pass = g_round_ok;
    const uint16_t ng_code = (g_ng_code != 0U) ? g_ng_code : APP_TEST_NG_CODE_MANUAL;

    ESP_LOGI(g_tag, "result: %s, ng_code=%u", pass ? "PASS" : "NG", (unsigned)ng_code);

    drv_line_sig_set_result(pass);
    drv_led_clear();

    if (g_fct_ready)
    {
        if (pass)
        {
            (void)app_fct_result_ok();
        }
        else
        {
            (void)app_fct_result_ng(ng_code);
        }

        (void)app_fct_end();
    }
}

/**
 * @brief 唯一阶段推进点：只看阶段返回值。
 *
 * @param step 当前阶段下标
 * @param pass 当前阶段是否通过
 * @return 下一阶段下标；失败直接返回 APP_TEST_STAGE_COUNT（失败即止）
 */
static uint8_t app_test_advance(uint8_t step, bool pass)
{
    if (!pass)
    {
        g_round_ok = false;

        if (g_ng_code == 0U)
        {
            g_ng_code = g_stages[step].ng_code;
        }

        return (uint8_t)APP_TEST_STAGE_COUNT;
    }

    return (uint8_t)(step + 1U);
}

/**
 * @brief TODO 阶段：复制骨架后换成本工装的第一个测试项。
 *
 * 阶段可以阻塞，但要按块让出 CPU。需要操作员输入的阶段，在自己的循环里按
 * 10 ms 周期采样：
 *
 *     drv_key_poll();
 *     if (drv_key_rising(DRV_KEY_ID_OP))
 *     {
 *         app_test_request_abort();
 *         return false;
 *     }
 *     vTaskDelay(pdMS_TO_TICKS(APP_TEST_TICK_MS));
 *
 * 需要非默认失败码时，在返回 false 之前调 app_test_set_ng_code()。
 *
 * @return true 本阶段通过
 */
static bool app_test_stage_todo(void)
{
    vTaskDelay(pdMS_TO_TICKS(APP_TEST_STAGE_TODO_MS));

    return true;
}

/**
 * @brief 覆盖本轮 NG 码。
 *
 * @param code NG 码，1~99
 */
void app_test_set_ng_code(uint16_t code)
{
    g_ng_code = code;
}

/**
 * @brief 声明操作员中止本轮：置中止码，由 app_test_transition() 当拍结束本轮。
 */
void app_test_request_abort(void)
{
    app_test_set_ng_code(APP_TEST_NG_CODE_ABORT);
    g_abort_now = true;
}
