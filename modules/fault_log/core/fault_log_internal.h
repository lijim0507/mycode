#ifndef __FAULT_LOG_INTERNAL_H_
#define __FAULT_LOG_INTERNAL_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdbool.h>
#include <stdint.h>

#include "fault_log.h"
#include "fault_log_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

#define FAULT_LOG_MAGIC                 0x474F4C46U     /* "FLOG" */
#define FAULT_LOG_FORMAT_VERSION        1U

/* 镜像各段的定长布局，编解码按这些长度逐字段写入和读出 */
#define FAULT_LOG_IMAGE_HEADER_SIZE     28U
#define FAULT_LOG_SUMMARY_SIZE          28U
#define FAULT_LOG_FREEZE_HEADER_SIZE    16U
#define FAULT_LOG_FREEZE_SIZE           (FAULT_LOG_FREEZE_HEADER_SIZE + \
                                         (FAULT_LOG_FREEZE_FRAME_SIZE))
#define FAULT_LOG_EVENT_SIZE            20U
#define FAULT_LOG_BOOT_SIZE             12U
#define FAULT_LOG_IMAGE_CRC_SIZE        4U

#define FAULT_LOG_IMAGE_SIZE            (FAULT_LOG_IMAGE_HEADER_SIZE + \
                                         ((FAULT_LOG_FAULT_MAX) * \
                                          ((FAULT_LOG_SUMMARY_SIZE) + (FAULT_LOG_FREEZE_SIZE))) + \
                                         ((FAULT_LOG_EVENT_MAX) * (FAULT_LOG_EVENT_SIZE)) + \
                                         ((FAULT_LOG_BOOT_MAX) * (FAULT_LOG_BOOT_SIZE)) + \
                                         (FAULT_LOG_IMAGE_CRC_SIZE))

#if ((FAULT_LOG_FAULT_MAX) < 1U) || ((FAULT_LOG_FAULT_MAX) > 64U)
#error "FAULT_LOG_FAULT_MAX must be in range 1..64"
#endif

#if ((FAULT_LOG_EVENT_MAX) < 2U) || ((FAULT_LOG_EVENT_MAX) > 255U)
#error "FAULT_LOG_EVENT_MAX must be in range 2..255"
#endif

#if ((FAULT_LOG_BOOT_MAX) < 2U) || ((FAULT_LOG_BOOT_MAX) > 255U)
#error "FAULT_LOG_BOOT_MAX must be in range 2..255"
#endif

#if ((FAULT_LOG_FREEZE_FRAME_SIZE) < 1U) || ((FAULT_LOG_FREEZE_FRAME_SIZE) > 128U)
#error "FAULT_LOG_FREEZE_FRAME_SIZE must be in range 1..128"
#endif

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief  镜像头部
 */
typedef struct
{
    uint32_t boot_id;
    uint32_t boot_count;
    uint32_t event_seq_next;
    uint16_t event_write;
    uint16_t event_stored;
    uint8_t  boot_write;
    uint8_t  boot_stored;
    uint16_t rsvd;
} fault_log_header_t;

/**
 * @brief  故障摘要的 RAM 形式
 */
typedef struct
{
    uint16_t         fault_id;
    uint16_t         count;
    uint8_t          state;
    uint8_t          reason;
    uint8_t          site;
    uint8_t          rsvd;
    uint16_t         line;
    uint16_t         rsvd2;
    fault_log_time_t first;
    fault_log_time_t last;
} fault_log_summary_t;

/**
 * @brief  冻结帧的 RAM 形式
 */
typedef struct
{
    uint16_t         fault_id;
    uint8_t          reason;
    uint8_t          site;
    uint16_t         line;
    uint8_t          len;
    uint8_t          rsvd;
    fault_log_time_t time;
    uint8_t          data[FAULT_LOG_FREEZE_FRAME_SIZE];
} fault_log_freeze_record_t;

/**
 * @brief  事件记录的 RAM 形式
 */
typedef struct
{
    uint32_t         seq;
    uint16_t         code;
    uint16_t         line;
    fault_log_time_t time;
    uint8_t          type;
    uint8_t          reason;
    uint8_t          site;
    uint8_t          rsvd;
} fault_log_event_record_t;

/**
 * @brief  模块完整 RAM 状态，落盘时整体编码成镜像
 */
typedef struct
{
    bool                       initialized;
    bool                       dirty;
    uint32_t                   last_save_ms;
    fault_log_header_t         header;
    fault_log_summary_t        summaries[FAULT_LOG_FAULT_MAX];
    fault_log_freeze_record_t  freezes[FAULT_LOG_FAULT_MAX];
    fault_log_event_record_t   events[FAULT_LOG_EVENT_MAX];
    fault_log_boot_t           boots[FAULT_LOG_BOOT_MAX];
} fault_log_state_t;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief  计算 CRC-32（多项式 0xEDB88320，初值全 1，结果取反）
 *
 * @param  data  数据起始地址
 * @param  len   字节数
 * @return 校验值
 */
uint32_t fault_log_store_crc32(const uint8_t *data, uint32_t len);

/**
 * @brief  把 RAM 状态编码为定长镜像
 *
 * @param  state     模块状态，不能为 NULL
 * @param  buf       输出缓冲区，不能为 NULL
 * @param  buf_size  缓冲区容量
 * @return 实际写入字节数；容量不足或参数错误返回 0
 */
uint32_t fault_log_store_encode(const fault_log_state_t *state, uint8_t *buf,
                                uint32_t buf_size);

/**
 * @brief  校验并解码定长镜像
 *
 * @param  state  输出状态，不能为 NULL
 * @param  buf    镜像数据，不能为 NULL
 * @param  len    镜像长度
 * @return 0: 成功, -1: 长度、magic、版本或 CRC 不符
 */
int fault_log_store_decode(fault_log_state_t *state, const uint8_t *buf,
                           uint32_t len);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
