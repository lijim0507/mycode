/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "fault_log_internal.h"

#include <stddef.h>

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                      Prototypes Of Local Functions                       */
/****************************************************************************/
static void     fault_log_put_u8(uint8_t **cursor, uint8_t value);
static void     fault_log_put_u16(uint8_t **cursor, uint16_t value);
static void     fault_log_put_u32(uint8_t **cursor, uint32_t value);
static uint8_t  fault_log_get_u8(const uint8_t **cursor);
static uint16_t fault_log_get_u16(const uint8_t **cursor);
static uint32_t fault_log_get_u32(const uint8_t **cursor);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  计算 CRC-32
 *
 * @param  data  数据起始地址
 * @param  len   字节数
 * @return 校验值
 */
uint32_t fault_log_store_crc32(const uint8_t *data, uint32_t len)
{
    uint32_t crc;
    uint32_t i;
    uint8_t  bit;

    if (data == NULL)
    {
        return 0U;
    }

    crc = 0xFFFFFFFFU;

    for (i = 0; i < len; i++)
    {
        crc ^= data[i];
        for (bit = 0U; bit < 8U; bit++)
        {
            if ((crc & 1U) != 0U)
            {
                crc = (crc >> 1) ^ 0xEDB88320U;
            }
            else
            {
                crc >>= 1;
            }
        }
    }

    return ~crc;
}

/**
 * @brief  把 RAM 状态编码为定长镜像
 *
 * @param  state     模块状态，不能为 NULL
 * @param  buf       输出缓冲区，不能为 NULL
 * @param  buf_size  缓冲区容量
 * @return 实际写入字节数；容量不足或参数错误返回 0
 */
uint32_t fault_log_store_encode(const fault_log_state_t *state, uint8_t *buf,
                                uint32_t buf_size)
{
    uint8_t *cursor;
    uint32_t crc;
    uint32_t i;
    uint8_t  b;

    if (state == NULL || buf == NULL || buf_size < FAULT_LOG_IMAGE_SIZE)
    {
        return 0U;
    }

    cursor = buf;

    fault_log_put_u32(&cursor, FAULT_LOG_MAGIC);
    fault_log_put_u16(&cursor, FAULT_LOG_FORMAT_VERSION);
    fault_log_put_u16(&cursor, 0U);
    fault_log_put_u32(&cursor, state->header.boot_id);
    fault_log_put_u32(&cursor, state->header.boot_count);
    fault_log_put_u32(&cursor, state->header.event_seq_next);
    fault_log_put_u16(&cursor, state->header.event_write);
    fault_log_put_u16(&cursor, state->header.event_stored);
    fault_log_put_u8(&cursor, state->header.boot_write);
    fault_log_put_u8(&cursor, state->header.boot_stored);
    fault_log_put_u16(&cursor, 0U);

    for (i = 0U; i < FAULT_LOG_FAULT_MAX; i++)
    {
        const fault_log_summary_t *summary = &state->summaries[i];

        fault_log_put_u16(&cursor, summary->fault_id);
        fault_log_put_u16(&cursor, summary->count);
        fault_log_put_u8(&cursor, summary->state);
        fault_log_put_u8(&cursor, summary->reason);
        fault_log_put_u8(&cursor, summary->site);
        fault_log_put_u8(&cursor, 0U);
        fault_log_put_u16(&cursor, summary->line);
        fault_log_put_u16(&cursor, 0U);
        fault_log_put_u32(&cursor, summary->first.boot_id);
        fault_log_put_u32(&cursor, summary->first.uptime_ms);
        fault_log_put_u32(&cursor, summary->last.boot_id);
        fault_log_put_u32(&cursor, summary->last.uptime_ms);
    }

    for (i = 0U; i < FAULT_LOG_FAULT_MAX; i++)
    {
        const fault_log_freeze_record_t *freeze = &state->freezes[i];

        fault_log_put_u16(&cursor, freeze->fault_id);
        fault_log_put_u8(&cursor, freeze->reason);
        fault_log_put_u8(&cursor, freeze->site);
        fault_log_put_u16(&cursor, freeze->line);
        fault_log_put_u8(&cursor, freeze->len);
        fault_log_put_u8(&cursor, 0U);
        fault_log_put_u32(&cursor, freeze->time.boot_id);
        fault_log_put_u32(&cursor, freeze->time.uptime_ms);

        for (b = 0U; b < FAULT_LOG_FREEZE_FRAME_SIZE; b++)
        {
            fault_log_put_u8(&cursor, freeze->data[b]);
        }
    }

    for (i = 0U; i < FAULT_LOG_EVENT_MAX; i++)
    {
        const fault_log_event_record_t *event = &state->events[i];

        fault_log_put_u32(&cursor, event->seq);
        fault_log_put_u8(&cursor, event->type);
        fault_log_put_u8(&cursor, event->reason);
        fault_log_put_u8(&cursor, event->site);
        fault_log_put_u8(&cursor, 0U);
        fault_log_put_u16(&cursor, event->code);
        fault_log_put_u16(&cursor, event->line);
        fault_log_put_u32(&cursor, event->time.boot_id);
        fault_log_put_u32(&cursor, event->time.uptime_ms);
    }

    for (i = 0U; i < FAULT_LOG_BOOT_MAX; i++)
    {
        const fault_log_boot_t *boot = &state->boots[i];

        fault_log_put_u32(&cursor, boot->boot_id);
        fault_log_put_u32(&cursor, boot->fw_version);
        fault_log_put_u8(&cursor, boot->reset_reason);
        fault_log_put_u8(&cursor, 0U);
        fault_log_put_u8(&cursor, 0U);
        fault_log_put_u8(&cursor, 0U);
    }

    crc = fault_log_store_crc32(buf, (uint32_t)(cursor - buf));
    fault_log_put_u32(&cursor, crc);

    return (uint32_t)(cursor - buf);
}

/**
 * @brief  校验并解码定长镜像
 *
 * @param  state  输出状态，不能为 NULL
 * @param  buf    镜像数据，不能为 NULL
 * @param  len    镜像长度
 * @return 0: 成功, -1: 长度、magic、版本或 CRC 不符
 */
int fault_log_store_decode(fault_log_state_t *state, const uint8_t *buf,
                           uint32_t len)
{
    const uint8_t *cursor;
    const uint8_t *tail;
    uint32_t       calc_crc;
    uint32_t       stored_crc;
    uint32_t       i;
    uint8_t        b;

    if (state == NULL || buf == NULL || len != FAULT_LOG_IMAGE_SIZE)
    {
        return -1;
    }

    tail = buf + len - FAULT_LOG_IMAGE_CRC_SIZE;
    stored_crc = fault_log_get_u32(&tail);
    calc_crc = fault_log_store_crc32(buf, len - FAULT_LOG_IMAGE_CRC_SIZE);

    if (stored_crc != calc_crc)
    {
        return -1;
    }

    cursor = buf;

    if (fault_log_get_u32(&cursor) != FAULT_LOG_MAGIC)
    {
        return -1;
    }

    if (fault_log_get_u16(&cursor) != FAULT_LOG_FORMAT_VERSION)
    {
        return -1;
    }

    (void)fault_log_get_u16(&cursor);

    state->header.boot_id = fault_log_get_u32(&cursor);
    state->header.boot_count = fault_log_get_u32(&cursor);
    state->header.event_seq_next = fault_log_get_u32(&cursor);
    state->header.event_write = fault_log_get_u16(&cursor);
    state->header.event_stored = fault_log_get_u16(&cursor);
    state->header.boot_write = fault_log_get_u8(&cursor);
    state->header.boot_stored = fault_log_get_u8(&cursor);
    (void)fault_log_get_u16(&cursor);

    if (state->header.event_write >= FAULT_LOG_EVENT_MAX ||
        state->header.event_stored > FAULT_LOG_EVENT_MAX ||
        state->header.boot_write >= FAULT_LOG_BOOT_MAX ||
        state->header.boot_stored > FAULT_LOG_BOOT_MAX)
    {
        return -1;
    }

    for (i = 0U; i < FAULT_LOG_FAULT_MAX; i++)
    {
        fault_log_summary_t *summary = &state->summaries[i];

        summary->fault_id = fault_log_get_u16(&cursor);
        summary->count = fault_log_get_u16(&cursor);
        summary->state = fault_log_get_u8(&cursor);
        summary->reason = fault_log_get_u8(&cursor);
        summary->site = fault_log_get_u8(&cursor);
        (void)fault_log_get_u8(&cursor);
        summary->line = fault_log_get_u16(&cursor);
        (void)fault_log_get_u16(&cursor);
        summary->first.boot_id = fault_log_get_u32(&cursor);
        summary->first.uptime_ms = fault_log_get_u32(&cursor);
        summary->last.boot_id = fault_log_get_u32(&cursor);
        summary->last.uptime_ms = fault_log_get_u32(&cursor);
    }

    for (i = 0U; i < FAULT_LOG_FAULT_MAX; i++)
    {
        fault_log_freeze_record_t *freeze = &state->freezes[i];

        freeze->fault_id = fault_log_get_u16(&cursor);
        freeze->reason = fault_log_get_u8(&cursor);
        freeze->site = fault_log_get_u8(&cursor);
        freeze->line = fault_log_get_u16(&cursor);
        freeze->len = fault_log_get_u8(&cursor);
        (void)fault_log_get_u8(&cursor);
        freeze->time.boot_id = fault_log_get_u32(&cursor);
        freeze->time.uptime_ms = fault_log_get_u32(&cursor);

        if (freeze->len > FAULT_LOG_FREEZE_FRAME_SIZE)
        {
            return -1;
        }

        for (b = 0U; b < FAULT_LOG_FREEZE_FRAME_SIZE; b++)
        {
            freeze->data[b] = fault_log_get_u8(&cursor);
        }
    }

    for (i = 0U; i < FAULT_LOG_EVENT_MAX; i++)
    {
        fault_log_event_record_t *event = &state->events[i];

        event->seq = fault_log_get_u32(&cursor);
        event->type = fault_log_get_u8(&cursor);
        event->reason = fault_log_get_u8(&cursor);
        event->site = fault_log_get_u8(&cursor);
        (void)fault_log_get_u8(&cursor);
        event->code = fault_log_get_u16(&cursor);
        event->line = fault_log_get_u16(&cursor);
        event->time.boot_id = fault_log_get_u32(&cursor);
        event->time.uptime_ms = fault_log_get_u32(&cursor);
    }

    for (i = 0U; i < FAULT_LOG_BOOT_MAX; i++)
    {
        fault_log_boot_t *boot = &state->boots[i];

        boot->boot_id = fault_log_get_u32(&cursor);
        boot->fw_version = fault_log_get_u32(&cursor);
        boot->reset_reason = fault_log_get_u8(&cursor);
        boot->rsvd[0] = fault_log_get_u8(&cursor);
        boot->rsvd[1] = fault_log_get_u8(&cursor);
        boot->rsvd[2] = fault_log_get_u8(&cursor);
    }

    (void)fault_log_get_u32(&cursor);

    if (cursor != buf + len)
    {
        return -1;
    }

    return 0;
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief  写入一个字节并前移游标
 *
 * @param  cursor  游标指针
 * @param  value   写入值
 */
static void fault_log_put_u8(uint8_t **cursor, uint8_t value)
{
    (*cursor)[0] = value;
    *cursor += 1;
}

/**
 * @brief  按小端写入 16 位并前移游标
 *
 * @param  cursor  游标指针
 * @param  value   写入值
 */
static void fault_log_put_u16(uint8_t **cursor, uint16_t value)
{
    (*cursor)[0] = (uint8_t)(value & 0xFFU);
    (*cursor)[1] = (uint8_t)((value >> 8) & 0xFFU);
    *cursor += 2;
}

/**
 * @brief  按小端写入 32 位并前移游标
 *
 * @param  cursor  游标指针
 * @param  value   写入值
 */
static void fault_log_put_u32(uint8_t **cursor, uint32_t value)
{
    (*cursor)[0] = (uint8_t)(value & 0xFFU);
    (*cursor)[1] = (uint8_t)((value >> 8) & 0xFFU);
    (*cursor)[2] = (uint8_t)((value >> 16) & 0xFFU);
    (*cursor)[3] = (uint8_t)((value >> 24) & 0xFFU);
    *cursor += 4;
}

/**
 * @brief  读取一个字节并前移游标
 *
 * @param  cursor  游标指针
 * @return 读到的值
 */
static uint8_t fault_log_get_u8(const uint8_t **cursor)
{
    uint8_t value;

    value = (*cursor)[0];
    *cursor += 1;

    return value;
}

/**
 * @brief  按小端读取 16 位并前移游标
 *
 * @param  cursor  游标指针
 * @return 读到的值
 */
static uint16_t fault_log_get_u16(const uint8_t **cursor)
{
    uint16_t value;

    value = (uint16_t)(*cursor)[0];
    value |= (uint16_t)((uint16_t)(*cursor)[1] << 8);
    *cursor += 2;

    return value;
}

/**
 * @brief  按小端读取 32 位并前移游标
 *
 * @param  cursor  游标指针
 * @return 读到的值
 */
static uint32_t fault_log_get_u32(const uint8_t **cursor)
{
    uint32_t value;

    value = (uint32_t)(*cursor)[0];
    value |= (uint32_t)((uint32_t)(*cursor)[1] << 8);
    value |= (uint32_t)((uint32_t)(*cursor)[2] << 16);
    value |= (uint32_t)((uint32_t)(*cursor)[3] << 24);
    *cursor += 4;

    return value;
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
