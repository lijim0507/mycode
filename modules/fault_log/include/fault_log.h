#ifndef __FAULT_LOG_H_
#define __FAULT_LOG_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stdint.h>

#include "fault_log_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* 故障码 0 保留，表示无效槽位 */
#define FAULT_LOG_FAULT_ID_NONE         0U

/* 故障状态位，读取 fault_log_fault_info_t.state 时使用 */
#define FAULT_LOG_STATE_ACTIVE          0x01U   /* 本次开机内当前有效 */
#define FAULT_LOG_STATE_CONFIRMED       0x02U   /* 至少确认过一次 */
#define FAULT_LOG_STATE_FROZEN          0x04U   /* 已抓取冻结帧 */

/* 单条上报允许携带的冻结帧最大字节数 */
#define FAULT_LOG_DETAIL_MAX            FAULT_LOG_FREEZE_FRAME_SIZE

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/**
 * @brief 记录时基
 * @note  没有 RTC 时用“开机编号 + 本次开机内的运行时长”还原时间线
 */
typedef struct
{
    uint32_t boot_id;       /* 开机编号，从 1 开始逐次递增 */
    uint32_t uptime_ms;     /* 本次开机内的运行时长（毫秒） */
} fault_log_time_t;

/**
 * @brief 事件类型
 */
typedef enum
{
    FAULT_LOG_EVENT_FAULT_SET = 1,  /* 故障本次开机首次置位，code = 故障码 */
    FAULT_LOG_EVENT_FAULT_CLEAR,    /* 故障恢复，code = 故障码 */
    FAULT_LOG_EVENT_BOOT,           /* 开机，code = 平台复位原因 */
    FAULT_LOG_EVENT_WARNING,        /* 告警进入，code 由业务定义 */
    FAULT_LOG_EVENT_OTA,            /* OTA 结果，code 由业务定义 */
    FAULT_LOG_EVENT_USER,           /* 业务自定义关键事件，code 由业务定义 */
} fault_log_event_type_t;

/**
 * @brief 一次故障上报的内容
 * @note  site 是调用点的稳定编号，line 只做辅助定位；
 *        某个故障第一次带 detail 上报时抓取冻结帧，之后不再覆盖
 */
typedef struct
{
    uint16_t       fault_id;    /* 故障码，非 0 */
    uint8_t        reason;      /* 原因码，由业务模块定义 */
    uint8_t        site;        /* 站点号，稳定标识调用点 */
    uint16_t       line;        /* 源码行号，辅助定位 */
    uint8_t        detail_len;  /* 冻结帧长度，0~FAULT_LOG_DETAIL_MAX */
    const uint8_t *detail;      /* 冻结帧原始数据，detail_len 为 0 时可为 NULL */
} fault_log_report_t;

/**
 * @brief 故障摘要，对应一个故障槽位
 */
typedef struct
{
    uint16_t         fault_id;      /* 故障码 */
    uint16_t         count;         /* 累计确认次数，饱和到 65535 */
    uint16_t         line;          /* 最近一次上报的源码行号 */
    uint8_t          state;         /* FAULT_LOG_STATE_xxx 位组合 */
    uint8_t          reason;        /* 最近一次原因码 */
    uint8_t          site;          /* 最近一次站点号 */
    uint8_t          rsvd;
    fault_log_time_t first;         /* 首次确认时间 */
    fault_log_time_t last;          /* 最近一次上报时间 */
} fault_log_fault_info_t;

/**
 * @brief 冻结帧：故障第一次带数据的现场快照
 */
typedef struct
{
    uint16_t         fault_id;      /* 故障码 */
    uint16_t         line;          /* 抓取点的源码行号 */
    uint8_t          reason;        /* 原因码 */
    uint8_t          site;          /* 站点号 */
    uint8_t          len;           /* 有效字节数，0 表示没有抓取 */
    uint8_t          rsvd;
    fault_log_time_t time;          /* 抓取时刻 */
    uint8_t          data[FAULT_LOG_FREEZE_FRAME_SIZE]; /* 原始快照数据 */
} fault_log_freeze_info_t;

/**
 * @brief 事件流水中的一条记录
 */
typedef struct
{
    uint32_t               seq;     /* 事件序号，跨开机单调递增 */
    uint16_t               code;    /* 故障码或事件码，含义由 type 决定 */
    uint16_t               line;    /* 源码行号，非故障事件为 0 */
    fault_log_time_t       time;    /* 事件发生时刻 */
    fault_log_event_type_t type;    /* 事件类型 */
    uint8_t                reason;  /* 原因码，非故障事件为 0 */
    uint8_t                site;    /* 站点号，非故障事件为 0 */
    uint8_t                rsvd;
} fault_log_event_info_t;

/**
 * @brief 一次开机的记录
 */
typedef struct
{
    uint32_t boot_id;           /* 开机编号 */
    uint32_t fw_version;        /* 当时固件的版本编码 */
    uint8_t  reset_reason;      /* 平台复位原因，由 port 定义取值 */
    uint8_t  rsvd[3];
} fault_log_boot_t;

/**
 * @brief 模块概况
 */
typedef struct
{
    uint16_t format_version;    /* 存储格式版本 */
    uint16_t fault_count;       /* 已占用的故障槽位数 */
    uint8_t  event_stored;      /* 当前保留的事件条数 */
    uint8_t  boot_stored;       /* 当前保留的开机记录条数，含本次 */
    uint16_t rsvd;
    uint32_t boot_id;           /* 本次开机编号 */
    uint32_t boot_count;        /* 累计开机次数 */
    uint32_t event_seq_next;    /* 下一条事件的序号 */
} fault_log_info_t;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/*
 * 返回值约定：
 *    0: 成功
 *   -1: 模块未初始化
 *   -2: 参数错误，或读取的记录不存在
 *   -3: 故障槽位已满
 *   -4: 落盘失败
 *
 * 线程约束：
 *   fault_log_report() / fault_log_clear_xxx() / fault_log_record_event()
 *   可在任意任务上下文调用，内部通过 port 的 lock/unlock 保护 RAM 状态；
 *   fault_log_poll() / fault_log_flush() / fault_log_erase_xxx() 只允许
 *   在同一个任务上下文调用，不要并发。
 */

/**
 * @brief  初始化故障记录模块
 *
 * 从平台存储读取上次镜像；magic、格式版本或 CRC 不符时重建为空镜像。
 * 平台读取失败时保留旧记录并直接报错，不会覆盖历史。
 * 随后按运行中的镜像自增开机编号，追加一条开机记录和一条 BOOT 事件，
 * 并把上一轮遗留的 ACTIVE 位全部清掉（ACTIVE 只在本轮开机内有效）。
 * 初始化结束前会立即落盘一次。
 *
 * @return 0: 成功, -2: port 驱动不完整, -3: 平台存储初始化或读取失败,
 *         -4: 首次落盘失败（模块仍可用，poll/flush 会重试）
 * @note   模块为单实例；重复调用直接返回 0。平台 NVS 等存储需由应用
 *         在调用本函数前完成初始化。
 */
int fault_log_init(void);

/**
 * @brief  反初始化故障记录模块
 *
 * 有未落盘改动时先落盘，再关闭平台存储。
 *
 * @return 0: 成功, -4: 落盘失败（存储已关闭，记录可能丢失）
 * @note   只能在所有上报任务停止后调用。
 */
int fault_log_deinit(void);

/**
 * @brief  上报一次故障
 *
 * 同一个故障码在本次开机内第一次上报时：累计次数加一、更新首次/最近时间、
 * 抓取冻结帧（若本次带 detail 且之前未抓取过）、追加一条
 * FAULT_LOG_EVENT_FAULT_SET 事件。同一故障重复上报只更新计数和最近时间，
 * 不重复写事件。调用方需自己完成去抖，本模块只做边沿判断。
 *
 * @param  report  上报内容，不能为 NULL，fault_id 不能为 0
 * @return 0: 成功, -1: 未初始化, -2: 参数错误, -3: 故障槽位已满
 * @note   重复上报会不断刷新 dirty 标记，实际落盘由 poll/flush 合并。
 */
int fault_log_report(const fault_log_report_t *report);

/**
 * @brief  清除单个故障的 ACTIVE 状态（故障恢复）
 *
 * 故障在本次开机内仍处于 ACTIVE 时清除该位，并追加一条
 * FAULT_LOG_EVENT_FAULT_CLEAR 事件；累计次数、首次时间、冻结帧保持不变。
 *
 * @param  fault_id  故障码
 * @return 0: 成功（包括本来就不在 ACTIVE 的情况）, -1: 未初始化,
 *         -2: fault_id 为 0
 */
int fault_log_clear_fault(uint16_t fault_id);

/**
 * @brief  清除所有故障的 ACTIVE 状态
 *
 * 每个处于 ACTIVE 的故障都会追加一条恢复事件。
 *
 * @return 0: 成功, -1: 未初始化
 */
int fault_log_clear_active(void);

/**
 * @brief  记录一条非故障类关键事件
 *
 * 用于 OTA 结果、告警进入、业务自定义标记；故障置位/恢复/开机事件
 * 由模块自己维护，不能通过本接口写入。
 *
 * @param  type  事件类型，只允许 WARNING / OTA / USER
 * @param  code  事件码，含义由业务定义
 * @return 0: 成功, -1: 未初始化, -2: 事件类型不允许
 */
int fault_log_record_event(fault_log_event_type_t type, uint16_t code);

/**
 * @brief  周期轮询，合并落盘
 *
 * 有未落盘改动且距上次落盘超过 FAULT_LOG_FLUSH_MIN_MS 时写入一次，
 * 用于吸收故障风暴期间的重复上报。调用方按任意周期（例如 100ms~1s）
 * 调用即可，模块内部不计时、不阻塞等待。
 *
 * @return 0: 成功（含无需落盘）, -1: 未初始化, -4: 落盘失败（保留 dirty）
 */
int fault_log_poll(void);

/**
 * @brief  立即落盘
 *
 * 用于关机、OTA 前等必须保存现场的时机；没有改动时直接返回 0。
 *
 * @return 0: 成功, -1: 未初始化, -4: 落盘失败（保留 dirty）
 */
int fault_log_flush(void);

/**
 * @brief  读取模块概况
 *
 * @param  info  输出结构体，不能为 NULL
 * @return 0: 成功, -1: 未初始化, -2: 参数错误
 */
int fault_log_get_info(fault_log_info_t *info);

/**
 * @brief  按序号读取故障摘要
 *
 * index 只在已占用的槽位之间编号，从 0 到 fault_count - 1。
 *
 * @param  index  槽位序号
 * @param  info   输出结构体，不能为 NULL
 * @return 0: 成功, -1: 未初始化, -2: 序号越界或参数错误
 */
int fault_log_get_fault(uint16_t index, fault_log_fault_info_t *info);

/**
 * @brief  按故障码读取冻结帧
 *
 * @param  fault_id  故障码
 * @param  freeze    输出结构体，不能为 NULL
 * @return 0: 成功, -1: 未初始化, -2: 故障不存在或尚未抓取冻结帧
 */
int fault_log_get_freeze(uint16_t fault_id, fault_log_freeze_info_t *freeze);

/**
 * @brief  读取事件流水
 *
 * index 以当前保留的最旧事件为 0，最新事件为 event_stored - 1。
 * 环形缓冲覆盖后，最旧事件会被自动挤掉。
 *
 * @param  index  事件序号，基于当前保留范围
 * @param  event  输出结构体，不能为 NULL
 * @return 0: 成功, -1: 未初始化, -2: 序号越界或参数错误
 */
int fault_log_get_event(uint16_t index, fault_log_event_info_t *event);

/**
 * @brief  读取开机记录
 *
 * index 以当前保留的最旧记录为 0，本次开机为 boot_stored - 1。
 *
 * @param  index  记录序号，基于当前保留范围
 * @param  boot   输出结构体，不能为 NULL
 * @return 0: 成功, -1: 未初始化, -2: 序号越界或参数错误
 */
int fault_log_get_boot(uint16_t index, fault_log_boot_t *boot);

/**
 * @brief  清空事件流水
 *
 * 故障摘要、冻结帧、开机记录和事件序号都保留；清空后新事件的 seq
 * 继续递增，便于外部发现断层。清空后立即落盘。
 *
 * @return 0: 成功, -1: 未初始化, -4: 落盘失败
 */
int fault_log_erase_events(void);

/**
 * @brief  清空全部故障数据
 *
 * 清掉故障摘要、冻结帧、事件流水和开机记录，保留开机编号、累计开机
 * 次数和事件序号，避免时基和序号回退；清空后重新写入本次开机记录，
 * 并立即落盘。
 *
 * @return 0: 成功, -1: 未初始化, -4: 落盘失败
 */
int fault_log_erase_all(void);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
