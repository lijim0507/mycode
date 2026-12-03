/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "fault_log.h"
#include "fault_log_config.h"
#include "fault_log_internal.h"
#include "fault_log_port.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/
static int  fault_log_slot_find(uint16_t fault_id);
static int  fault_log_slot_alloc(void);
static void fault_log_time_now(fault_log_time_t *time);
static void fault_log_event_append(uint8_t type, uint16_t code,
                                   uint8_t reason, uint8_t site, uint16_t line);
static void fault_log_boot_append(uint8_t reset_reason);
static void fault_log_clear_locked(int slot);
static int  fault_log_commit(void);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

static const fault_log_port_driver_t *g_driver;             /* 平台存储驱动 */
static fault_log_state_t              g_state;              /* RAM 镜像 */
static uint8_t                        g_image[FAULT_LOG_IMAGE_SIZE]; /* 编码缓冲 */

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  初始化故障记录模块
 *
 * @return 0: 成功, -2: port 驱动不完整, -3: 平台存储初始化失败,
 *         -4: 首次落盘失败（模块仍可用）
 */
int fault_log_init(void)
{
    const fault_log_port_driver_t *driver;
    uint32_t len = 0U;
    uint16_t i;
    int rc;

    if (g_state.initialized)
    {
        return 0;
    }

    driver = fault_log_port_get_driver();
    if (driver == NULL || driver->init == NULL || driver->deinit == NULL ||
        driver->load == NULL || driver->save == NULL ||
        driver->get_uptime_ms == NULL || driver->get_reset_reason == NULL ||
        driver->lock == NULL || driver->unlock == NULL)
    {
        return -2;
    }

    rc = driver->init();
    if (rc != 0)
    {
        return -3;
    }

    g_driver = driver;
    memset(&g_state, 0, sizeof(g_state));

    /* 没有旧镜像、镜像不兼容或校验失败时按空镜像重建；
     * 平台读取失败则保留原记录直接报错，避免把历史覆盖掉 */
    rc = driver->load(g_image, (uint32_t)sizeof(g_image), &len);
    if (rc < 0)
    {
        driver->deinit();
        g_driver = NULL;
        memset(&g_state, 0, sizeof(g_state));
        return -3;
    }

    if (rc == 0 && len > 0U)
    {
        if (fault_log_store_decode(&g_state, g_image, len) != 0)
        {
            memset(&g_state, 0, sizeof(g_state));
        }
    }

    /* ACTIVE 只表示本次开机内是否仍然有效，跨开机一律复位 */
    for (i = 0U; i < FAULT_LOG_FAULT_MAX; i++)
    {
        g_state.summaries[i].state &= (uint8_t)~FAULT_LOG_STATE_ACTIVE;
    }

    g_state.header.boot_id++;
    if (g_state.header.boot_id == 0U)
    {
        g_state.header.boot_id = 1U;
    }
    g_state.header.boot_count++;

    g_driver->lock();
    fault_log_boot_append(g_driver->get_reset_reason());
    fault_log_event_append((uint8_t)FAULT_LOG_EVENT_BOOT,
                           (uint16_t)g_driver->get_reset_reason(),
                           0U, 0U, 0U);
    g_state.dirty = true;
    g_driver->unlock();

    g_state.initialized = true;

    if (fault_log_commit() != 0)
    {
        return -4;
    }

    return 0;
}

/**
 * @brief  反初始化故障记录模块
 *
 * @return 0: 成功, -4: 落盘失败
 */
int fault_log_deinit(void)
{
    int rc = 0;

    if (!g_state.initialized)
    {
        return 0;
    }

    if (g_state.dirty)
    {
        rc = fault_log_commit();
    }

    if (g_driver != NULL && g_driver->deinit != NULL)
    {
        g_driver->deinit();
    }

    memset(&g_state, 0, sizeof(g_state));
    g_driver = NULL;

    return (rc == 0) ? 0 : -4;
}

/**
 * @brief  上报一次故障
 *
 * @param  report  上报内容
 * @return 0: 成功, -1: 未初始化, -2: 参数错误, -3: 故障槽位已满
 */
int fault_log_report(const fault_log_report_t *report)
{
    fault_log_summary_t      *summary;
    fault_log_freeze_record_t *freeze;
    fault_log_time_t          now;
    bool                      first_confirm;
    bool                      active;
    int                       slot;

    if (!g_state.initialized)
    {
        return -1;
    }

    if (report == NULL || report->fault_id == FAULT_LOG_FAULT_ID_NONE)
    {
        return -2;
    }

    if (report->detail_len > FAULT_LOG_DETAIL_MAX)
    {
        return -2;
    }

    if (report->detail_len > 0U && report->detail == NULL)
    {
        return -2;
    }

    g_driver->lock();

    slot = fault_log_slot_find(report->fault_id);
    if (slot < 0)
    {
        slot = fault_log_slot_alloc();
    }

    if (slot < 0)
    {
        g_driver->unlock();
        return -3;
    }

    summary = &g_state.summaries[slot];
    freeze = &g_state.freezes[slot];
    fault_log_time_now(&now);

    first_confirm = (summary->state & FAULT_LOG_STATE_CONFIRMED) == 0U;
    active = (summary->state & FAULT_LOG_STATE_ACTIVE) != 0U;

    summary->fault_id = report->fault_id;
    summary->reason = report->reason;
    summary->site = report->site;
    summary->line = report->line;
    summary->last = now;

    if (summary->count < UINT16_MAX)
    {
        summary->count++;
    }

    if (first_confirm)
    {
        summary->first = now;
    }

    /* 冻结帧只抓第一次带数据的现场，后续重复上报不再覆盖 */
    if ((summary->state & FAULT_LOG_STATE_FROZEN) == 0U &&
        report->detail_len > 0U)
    {
        freeze->fault_id = report->fault_id;
        freeze->reason = report->reason;
        freeze->site = report->site;
        freeze->line = report->line;
        freeze->len = report->detail_len;
        freeze->rsvd = 0U;
        freeze->time = now;
        memcpy(freeze->data, report->detail, report->detail_len);
        summary->state |= FAULT_LOG_STATE_FROZEN;
    }

    if (!active)
    {
        summary->state |= FAULT_LOG_STATE_ACTIVE | FAULT_LOG_STATE_CONFIRMED;
        fault_log_event_append(FAULT_LOG_EVENT_FAULT_SET, report->fault_id,
                               report->reason, report->site, report->line);
    }

    g_state.dirty = true;

    g_driver->unlock();

    return 0;
}

/**
 * @brief  清除单个故障的 ACTIVE 状态
 *
 * @param  fault_id  故障码
 * @return 0: 成功, -1: 未初始化, -2: fault_id 为 0
 */
int fault_log_clear_fault(uint16_t fault_id)
{
    int slot;

    if (!g_state.initialized)
    {
        return -1;
    }

    if (fault_id == FAULT_LOG_FAULT_ID_NONE)
    {
        return -2;
    }

    g_driver->lock();

    slot = fault_log_slot_find(fault_id);
    if (slot >= 0)
    {
        fault_log_clear_locked(slot);
    }

    g_driver->unlock();

    return 0;
}

/**
 * @brief  清除所有故障的 ACTIVE 状态
 *
 * @return 0: 成功, -1: 未初始化
 */
int fault_log_clear_active(void)
{
    uint16_t i;

    if (!g_state.initialized)
    {
        return -1;
    }

    g_driver->lock();

    for (i = 0U; i < FAULT_LOG_FAULT_MAX; i++)
    {
        if (g_state.summaries[i].fault_id != FAULT_LOG_FAULT_ID_NONE)
        {
            fault_log_clear_locked((int)i);
        }
    }

    g_driver->unlock();

    return 0;
}

/**
 * @brief  记录一条非故障类关键事件
 *
 * @param  type  事件类型
 * @param  code  事件码
 * @return 0: 成功, -1: 未初始化, -2: 事件类型不允许
 */
int fault_log_record_event(fault_log_event_type_t type, uint16_t code)
{
    if (!g_state.initialized)
    {
        return -1;
    }

    if (type != FAULT_LOG_EVENT_WARNING && type != FAULT_LOG_EVENT_OTA &&
        type != FAULT_LOG_EVENT_USER)
    {
        return -2;
    }

    g_driver->lock();
    fault_log_event_append((uint8_t)type, code, 0U, 0U, 0U);
    g_state.dirty = true;
    g_driver->unlock();

    return 0;
}

/**
 * @brief  周期轮询，合并落盘
 *
 * @return 0: 成功（含无需落盘）, -1: 未初始化, -4: 落盘失败
 */
int fault_log_poll(void)
{
    uint32_t now;

    if (!g_state.initialized)
    {
        return -1;
    }

    if (!g_state.dirty)
    {
        return 0;
    }

    now = g_driver->get_uptime_ms();
    if ((now - g_state.last_save_ms) < FAULT_LOG_FLUSH_MIN_MS)
    {
        return 0;
    }

    return fault_log_commit();
}

/**
 * @brief  立即落盘
 *
 * @return 0: 成功（含没有改动）, -1: 未初始化, -4: 落盘失败
 */
int fault_log_flush(void)
{
    if (!g_state.initialized)
    {
        return -1;
    }

    if (!g_state.dirty)
    {
        return 0;
    }

    return fault_log_commit();
}

/**
 * @brief  读取模块概况
 *
 * @param  info  输出结构体
 * @return 0: 成功, -1: 未初始化, -2: 参数错误
 */
int fault_log_get_info(fault_log_info_t *info)
{
    uint16_t i;
    uint16_t count = 0U;

    if (!g_state.initialized)
    {
        return -1;
    }

    if (info == NULL)
    {
        return -2;
    }

    g_driver->lock();

    for (i = 0U; i < FAULT_LOG_FAULT_MAX; i++)
    {
        if (g_state.summaries[i].fault_id != FAULT_LOG_FAULT_ID_NONE)
        {
            count++;
        }
    }

    info->format_version = FAULT_LOG_FORMAT_VERSION;
    info->fault_count = count;
    info->event_stored = (uint8_t)g_state.header.event_stored;
    info->boot_stored = g_state.header.boot_stored;
    info->rsvd = 0U;
    info->boot_id = g_state.header.boot_id;
    info->boot_count = g_state.header.boot_count;
    info->event_seq_next = g_state.header.event_seq_next;

    g_driver->unlock();

    return 0;
}

/**
 * @brief  按序号读取故障摘要
 *
 * @param  index  已占用槽位之间的序号
 * @param  info   输出结构体
 * @return 0: 成功, -1: 未初始化, -2: 序号越界或参数错误
 */
int fault_log_get_fault(uint16_t index, fault_log_fault_info_t *info)
{
    uint16_t found = 0U;
    uint16_t i;
    int      rc = -2;

    if (!g_state.initialized)
    {
        return -1;
    }

    if (info == NULL)
    {
        return -2;
    }

    g_driver->lock();

    for (i = 0U; i < FAULT_LOG_FAULT_MAX; i++)
    {
        const fault_log_summary_t *summary = &g_state.summaries[i];

        if (summary->fault_id == FAULT_LOG_FAULT_ID_NONE)
        {
            continue;
        }

        if (found == index)
        {
            info->fault_id = summary->fault_id;
            info->count = summary->count;
            info->line = summary->line;
            info->state = summary->state;
            info->reason = summary->reason;
            info->site = summary->site;
            info->rsvd = 0U;
            info->first = summary->first;
            info->last = summary->last;
            rc = 0;
            break;
        }

        found++;
    }

    g_driver->unlock();

    return rc;
}

/**
 * @brief  按故障码读取冻结帧
 *
 * @param  fault_id  故障码
 * @param  freeze    输出结构体
 * @return 0: 成功, -1: 未初始化, -2: 故障不存在或尚未抓取冻结帧
 */
int fault_log_get_freeze(uint16_t fault_id, fault_log_freeze_info_t *freeze)
{
    const fault_log_summary_t      *summary;
    const fault_log_freeze_record_t *record;
    int slot;

    if (!g_state.initialized)
    {
        return -1;
    }

    if (freeze == NULL || fault_id == FAULT_LOG_FAULT_ID_NONE)
    {
        return -2;
    }

    g_driver->lock();

    slot = fault_log_slot_find(fault_id);
    if (slot < 0)
    {
        g_driver->unlock();
        return -2;
    }

    summary = &g_state.summaries[slot];
    record = &g_state.freezes[slot];

    if ((summary->state & FAULT_LOG_STATE_FROZEN) == 0U || record->len == 0U)
    {
        g_driver->unlock();
        return -2;
    }

    freeze->fault_id = record->fault_id;
    freeze->line = record->line;
    freeze->reason = record->reason;
    freeze->site = record->site;
    freeze->len = record->len;
    freeze->rsvd = 0U;
    freeze->time = record->time;
    memcpy(freeze->data, record->data, sizeof(freeze->data));

    g_driver->unlock();

    return 0;
}

/**
 * @brief  读取事件流水
 *
 * @param  index  以最旧事件为 0 的序号
 * @param  event  输出结构体
 * @return 0: 成功, -1: 未初始化, -2: 序号越界或参数错误
 */
int fault_log_get_event(uint16_t index, fault_log_event_info_t *event)
{
    const fault_log_event_record_t *record;
    uint32_t position;

    if (!g_state.initialized)
    {
        return -1;
    }

    if (event == NULL)
    {
        return -2;
    }

    g_driver->lock();

    if (index >= g_state.header.event_stored)
    {
        g_driver->unlock();
        return -2;
    }

    position = ((uint32_t)g_state.header.event_write +
                (uint32_t)FAULT_LOG_EVENT_MAX -
                (uint32_t)g_state.header.event_stored +
                (uint32_t)index) % (uint32_t)FAULT_LOG_EVENT_MAX;
    record = &g_state.events[position];

    event->seq = record->seq;
    event->code = record->code;
    event->line = record->line;
    event->time = record->time;
    event->type = (fault_log_event_type_t)record->type;
    event->reason = record->reason;
    event->site = record->site;
    event->rsvd = 0U;

    g_driver->unlock();

    return 0;
}

/**
 * @brief  读取开机记录
 *
 * @param  index  以最旧记录为 0 的序号
 * @param  boot   输出结构体
 * @return 0: 成功, -1: 未初始化, -2: 序号越界或参数错误
 */
int fault_log_get_boot(uint16_t index, fault_log_boot_t *boot)
{
    uint32_t position;

    if (!g_state.initialized)
    {
        return -1;
    }

    if (boot == NULL)
    {
        return -2;
    }

    g_driver->lock();

    if (index >= g_state.header.boot_stored)
    {
        g_driver->unlock();
        return -2;
    }

    position = ((uint32_t)g_state.header.boot_write +
                (uint32_t)FAULT_LOG_BOOT_MAX -
                (uint32_t)g_state.header.boot_stored +
                (uint32_t)index) % (uint32_t)FAULT_LOG_BOOT_MAX;
    *boot = g_state.boots[position];

    g_driver->unlock();

    return 0;
}

/**
 * @brief  清空事件流水
 *
 * @return 0: 成功, -1: 未初始化, -4: 落盘失败
 */
int fault_log_erase_events(void)
{
    if (!g_state.initialized)
    {
        return -1;
    }

    g_driver->lock();

    memset(g_state.events, 0, sizeof(g_state.events));
    g_state.header.event_write = 0U;
    g_state.header.event_stored = 0U;
    g_state.dirty = true;

    g_driver->unlock();

    return fault_log_commit();
}

/**
 * @brief  清空全部故障数据
 *
 * @return 0: 成功, -1: 未初始化, -4: 落盘失败
 */
int fault_log_erase_all(void)
{
    if (!g_state.initialized)
    {
        return -1;
    }

    g_driver->lock();

    memset(g_state.summaries, 0, sizeof(g_state.summaries));
    memset(g_state.freezes, 0, sizeof(g_state.freezes));
    memset(g_state.events, 0, sizeof(g_state.events));
    memset(g_state.boots, 0, sizeof(g_state.boots));

    g_state.header.event_write = 0U;
    g_state.header.event_stored = 0U;
    g_state.header.boot_write = 0U;
    g_state.header.boot_stored = 0U;

    /* 清空后仍保留本次开机记录，读取方不会看到空的开机环 */
    fault_log_boot_append(g_driver->get_reset_reason());
    g_state.dirty = true;

    g_driver->unlock();

    return fault_log_commit();
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief  按故障码查找槽位
 *
 * 调用方需持有锁。
 *
 * @param  fault_id  故障码
 * @return 槽位下标，未找到返回 -1
 */
static int fault_log_slot_find(uint16_t fault_id)
{
    uint16_t i;

    for (i = 0U; i < FAULT_LOG_FAULT_MAX; i++)
    {
        if (g_state.summaries[i].fault_id == fault_id)
        {
            return (int)i;
        }
    }

    return -1;
}

/**
 * @brief  分配一个空闲槽位
 *
 * 调用方需持有锁。
 *
 * @return 槽位下标，槽位已满返回 -1
 */
static int fault_log_slot_alloc(void)
{
    uint16_t i;

    for (i = 0U; i < FAULT_LOG_FAULT_MAX; i++)
    {
        if (g_state.summaries[i].fault_id == FAULT_LOG_FAULT_ID_NONE)
        {
            return (int)i;
        }
    }

    return -1;
}

/**
 * @brief  生成当前时基
 *
 * 调用方需持有锁。
 *
 * @param  time  输出时基
 */
static void fault_log_time_now(fault_log_time_t *time)
{
    time->boot_id = g_state.header.boot_id;
    time->uptime_ms = g_driver->get_uptime_ms();
}

/**
 * @brief  追加一条事件到环形缓冲
 *
 * 调用方需持有锁。
 *
 * @param  type    事件类型
 * @param  code    事件码
 * @param  reason  原因码
 * @param  site    站点号
 * @param  line    源码行号
 */
static void fault_log_event_append(uint8_t type, uint16_t code,
                                   uint8_t reason, uint8_t site, uint16_t line)
{
    fault_log_event_record_t *event = &g_state.events[g_state.header.event_write];

    fault_log_time_now(&event->time);
    event->seq = g_state.header.event_seq_next++;
    event->type = type;
    event->code = code;
    event->reason = reason;
    event->site = site;
    event->line = line;
    event->rsvd = 0U;

    g_state.header.event_write =
        (uint16_t)((g_state.header.event_write + 1U) % FAULT_LOG_EVENT_MAX);

    if (g_state.header.event_stored < FAULT_LOG_EVENT_MAX)
    {
        g_state.header.event_stored++;
    }
}

/**
 * @brief  追加本次开机记录到环形缓冲
 *
 * 调用方需持有锁。
 *
 * @param  reset_reason  平台复位原因
 */
static void fault_log_boot_append(uint8_t reset_reason)
{
    fault_log_boot_t *boot = &g_state.boots[g_state.header.boot_write];

    boot->boot_id = g_state.header.boot_id;
    boot->fw_version = (uint32_t)FAULT_LOG_FW_VERSION;
    boot->reset_reason = reset_reason;
    boot->rsvd[0] = 0U;
    boot->rsvd[1] = 0U;
    boot->rsvd[2] = 0U;

    g_state.header.boot_write =
        (uint8_t)((g_state.header.boot_write + 1U) % FAULT_LOG_BOOT_MAX);

    if (g_state.header.boot_stored < FAULT_LOG_BOOT_MAX)
    {
        g_state.header.boot_stored++;
    }
}

/**
 * @brief  清除一个槽位的 ACTIVE 位并追加恢复事件
 *
 * 调用方需持有锁。
 *
 * @param  slot  槽位下标
 */
static void fault_log_clear_locked(int slot)
{
    fault_log_summary_t *summary = &g_state.summaries[slot];

    if ((summary->state & FAULT_LOG_STATE_ACTIVE) == 0U)
    {
        return;
    }

    summary->state &= (uint8_t)~FAULT_LOG_STATE_ACTIVE;

    fault_log_event_append(FAULT_LOG_EVENT_FAULT_CLEAR, summary->fault_id,
                           summary->reason, summary->site, summary->line);

    g_state.dirty = true;
}

/**
 * @brief  编码并写入平台存储
 *
 * 单上下文调用；编码时持锁取一致快照，实际写入在锁外完成。
 *
 * @return 0: 成功, -4: 落盘失败
 */
static int fault_log_commit(void)
{
    uint32_t len;
    int      rc;

    if (g_driver == NULL || g_driver->save == NULL)
    {
        return -4;
    }

    g_driver->lock();

    len = fault_log_store_encode(&g_state, g_image, (uint32_t)sizeof(g_image));
    if (len == 0U)
    {
        g_driver->unlock();
        return -4;
    }

    g_state.dirty = false;

    g_driver->unlock();

    rc = g_driver->save(g_image, len);
    if (rc != 0)
    {
        g_driver->lock();
        g_state.dirty = true;
        g_driver->unlock();
        return -4;
    }

    g_state.last_save_ms = g_driver->get_uptime_ms();

    return 0;
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
