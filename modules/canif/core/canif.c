/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include <stddef.h>
#include <string.h>

#include "canif.h"
#include "canif_port.h"

/*
 * CanIf 核心：
 * - 每个 canif_t 管理一个 CAN 控制器实例
 * - 后台任务负责 RX 分发、TX 队列和 bus-off 恢复
 * - port 层只提供硬件收发、状态和恢复原语
 */

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                         Prototypes Of Local Functions                    */
/****************************************************************************/

static void canif_task(void *arg);
static int canif_validate_config(const canif_config_t *config);
static int canif_tx_process(canif_t *canif);
static int canif_tx_push(canif_t *canif, const canif_tx_request_t *request);
static int canif_tx_peek(canif_t *canif, canif_tx_request_t *request);
static void canif_tx_pop(canif_t *canif);
static const canif_tx_pdu_t *canif_find_tx_pdu(canif_t *canif, uint8_t pdu_id);
static void canif_bus_service(canif_t *canif);

/****************************************************************************/
/*                          Global Variables                                */
/****************************************************************************/

static canif_t g_default_canif;

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

/**
 * @brief 初始化一个 CanIf 实例
 *
 * @param canif CanIf 实例指针
 * @param config 配置表指针，生命周期必须覆盖实例运行期
 * @return CANIF_OK 成功；CANIF_ERR_PARAM 实例、配置或 port 接口无效；
 *         CANIF_ERR_DRIVER 互斥锁、port 初始化或任务创建失败
 */
int canif_init(canif_t *canif, const canif_config_t *config)
{
    const canif_port_t *port;
    int ret;

    if (canif == NULL || config == NULL)
    {
        return CANIF_ERR_PARAM;
    }

    /* 已初始化则直接返回，避免重复创建后台任务 */
    if (canif->initialized)
    {
        return CANIF_OK;
    }

    /* 未显式指定 port 时使用平台默认控制器 */
    port = (config->port != NULL) ? config->port : canif_port_get_driver();
    /* 默认控制器或操作表无效 */
    if (port == NULL || port->ops == NULL)
    {
        return CANIF_ERR_PARAM;
    }

    /* init/send/receive 是 port 必须实现的最小接口 */
    if (port->ops->init == NULL ||
        port->ops->send == NULL ||
        port->ops->receive == NULL)
    {
        return CANIF_ERR_PARAM;
    }

    ret = canif_validate_config(config);
    if (ret != CANIF_OK)
    {
        return ret;
    }

    (void)memset(canif, 0, sizeof(*canif));

    canif->config = config;
    canif->port = port;

    /* 锁初始化失败时未触碰控制器，直接返回 */
    if (canif_port_lock_init() != 0)
    {
        canif->config = NULL;
        canif->port = NULL;
        return CANIF_ERR_DRIVER;
    }

    /* port 初始化失败时不调用 deinit，避免误释放已被其他实例占用的控制器 */
    ret = canif->port->ops->init(canif->port->ctx);
    if (ret != CANIF_PORT_OK)
    {
        canif->config = NULL;
        canif->port = NULL;
        return CANIF_ERR_DRIVER;
    }

    canif->state = CANIF_STATE_STARTED;
    canif->pdu_mode = CANIF_PDU_MODE_ONLINE;
    canif->initialized = 1;

    /* 任务创建失败时回滚控制器初始化 */
    if (canif_port_task_create(canif_task, canif, "canif",
                               CANIF_TASK_STACK, CANIF_TASK_PRIO) != 0)
    {
        canif->initialized = 0;
        canif->state = CANIF_STATE_STOPPED;

        /* 只有 port 提供 deinit 时才回滚硬件 */
        if (canif->port->ops->deinit != NULL)
        {
            (void)canif->port->ops->deinit(canif->port->ctx);
        }

        canif->config = NULL;
        canif->port = NULL;
        return CANIF_ERR_DRIVER;
    }

    return CANIF_OK;
}

/**
 * @brief 初始化默认 CanIf 实例
 *
 * @param config 配置表指针
 * @return CANIF_OK 成功；CANIF_ERR_PARAM 配置或 port 接口无效；
 *         CANIF_ERR_DRIVER 互斥锁、port 初始化或任务创建失败
 */
int canif_init_default(const canif_config_t *config)
{
    return canif_init(&g_default_canif, config);
}

/**
 * @brief 获取默认 CanIf 实例
 *
 * @return 默认实例指针
 */
canif_t *canif_default(void)
{
    return &g_default_canif;
}

/**
 * @brief 按 Tx PDU 编号发送一帧
 *
 * @param canif CanIf 实例指针
 * @param pdu_id 配置表中的 Tx PDU 编号
 * @param data 数据指针
 * @param len 数据长度，单位字节
 * @return CANIF_OK 成功入队；CANIF_ERR_STATE 实例未初始化或控制器未启动；
 *         CANIF_ERR_PDU PDU 不存在；CANIF_ERR_MODE PDU 模式禁止发送；
 *         CANIF_ERR_PARAM 数据指针或长度无效；CANIF_ERR_BUSY 发送队列已满
 */
int canif_transmit(canif_t *canif, uint8_t pdu_id, const uint8_t *data, uint8_t len)
{
    const canif_tx_pdu_t *pdu;
    canif_tx_request_t request;
    canif_state_t state;
    canif_pdu_mode_t mode;

    if (canif == NULL || !canif->initialized)
    {
        return CANIF_ERR_STATE;
    }

    if (data == NULL && len > 0)
    {
        return CANIF_ERR_PARAM;
    }

    if (len > CANIF_PORT_MAX_DLC)
    {
        return CANIF_ERR_PARAM;
    }

    pdu = canif_find_tx_pdu(canif, pdu_id);
    if (pdu == NULL)
    {
        return CANIF_ERR_PDU;
    }

    if (pdu->dlc != 0 && len > pdu->dlc)
    {
        return CANIF_ERR_PARAM;
    }

    canif_port_lock();
    state = canif->state;
    mode = canif->pdu_mode;
    canif_port_unlock();

    /* 控制器未启动时不允许发送 */
    if (state != CANIF_STATE_STARTED)
    {
        return CANIF_ERR_STATE;
    }

    /* always_on 的 PDU 不受 PDU 模式影响 */
    if (!pdu->always_on && mode != CANIF_PDU_MODE_ONLINE)
    {
        return CANIF_ERR_MODE;
    }

    (void)memset(&request, 0, sizeof(request));
    request.has_pdu = 1;
    request.pdu_id = pdu_id;
    request.frame.id = pdu->can_id;
    request.frame.id_type = pdu->id_type;
    request.frame.frame_type = CANIF_PORT_FRAME_DATA;
    request.frame.dlc = len;

    if (data != NULL && len > 0)
    {
        (void)memcpy(request.frame.data, data, len);
    }

    return canif_tx_push(canif, &request);
}

/**
 * @brief 按原始 CAN ID 发送一帧，不经过 PDU 表
 *
 * @param canif CanIf 实例指针
 * @param frame CAN 帧指针
 * @param always_on 非 0 表示不受 PDU 模式影响
 * @return CANIF_OK 成功入队；CANIF_ERR_STATE 实例未初始化或控制器未启动；
 *         CANIF_ERR_MODE PDU 模式禁止发送；CANIF_ERR_PARAM 帧指针、ID 类型或长度无效；
 *         CANIF_ERR_BUSY 发送队列已满
 */
int canif_transmit_raw(canif_t *canif, const canif_port_frame_t *frame, uint8_t always_on)
{
    canif_tx_request_t request;
    canif_state_t state;
    canif_pdu_mode_t mode;

    if (canif == NULL || !canif->initialized)
    {
        return CANIF_ERR_STATE;
    }

    if (frame == NULL)
    {
        return CANIF_ERR_PARAM;
    }

    if (frame->dlc > CANIF_PORT_MAX_DLC)
    {
        return CANIF_ERR_PARAM;
    }

    if (frame->id_type != CANIF_PORT_ID_STANDARD &&
        frame->id_type != CANIF_PORT_ID_EXTENDED)
    {
        return CANIF_ERR_PARAM;
    }

    canif_port_lock();
    state = canif->state;
    mode = canif->pdu_mode;
    canif_port_unlock();

    /* 控制器未启动时不允许发送 */
    if (state != CANIF_STATE_STARTED)
    {
        return CANIF_ERR_STATE;
    }

    /* always_on 的原始帧不受 PDU 模式影响 */
    if (!always_on && mode != CANIF_PDU_MODE_ONLINE)
    {
        return CANIF_ERR_MODE;
    }

    (void)memset(&request, 0, sizeof(request));
    request.has_pdu = 0;
    request.frame = *frame;

    return canif_tx_push(canif, &request);
}

/**
 * @brief 读取当前控制器状态
 *
 * @param canif CanIf 实例指针
 * @return CANIF_STATE_STOPPED 已停止；CANIF_STATE_STARTED 已启动；
 *         CANIF_STATE_BUS_OFF 处于 bus-off
 */
canif_state_t canif_get_state(canif_t *canif)
{
    canif_state_t state;

    if (canif == NULL || !canif->initialized)
    {
        return CANIF_STATE_STOPPED;
    }

    canif_port_lock();
    state = canif->state;
    canif_port_unlock();

    return state;
}

/**
 * @brief 读取当前 CanIf 状态
 *
 * @param canif CanIf 实例指针
 * @param status 状态输出指针
 * @return CANIF_OK 成功；CANIF_ERR_PARAM 实例未初始化或 status 为空
 */
int canif_get_status(canif_t *canif, canif_status_t *status)
{
    canif_port_status_t port_status;

    if (canif == NULL || status == NULL || !canif->initialized)
    {
        return CANIF_ERR_PARAM;
    }

    (void)memset(status, 0, sizeof(*status));

    canif_port_lock();
    status->state = canif->state;
    status->pdu_mode = canif->pdu_mode;
    status->tx_queue_count = canif->tx_count;
    status->bus_off_count = canif->bus_off_count;
    status->tx_dropped = canif->tx_dropped;
    canif_port_unlock();

    /* port 支持状态读取时补充错误计数 */
    if (canif->port->ops->get_status != NULL)
    {
        (void)memset(&port_status, 0, sizeof(port_status));

        if (canif->port->ops->get_status(canif->port->ctx, &port_status) == CANIF_PORT_OK)
        {
            status->tx_error_count = port_status.tx_error_count;
            status->rx_error_count = port_status.rx_error_count;
        }
    }

    return CANIF_OK;
}

/**
 * @brief 设置 PDU 模式
 *
 * @param canif CanIf 实例指针
 * @param mode 目标 PDU 模式
 * @return CANIF_OK 成功；CANIF_ERR_STATE 实例未初始化；CANIF_ERR_MODE 模式无效
 */
int canif_set_pdu_mode(canif_t *canif, canif_pdu_mode_t mode)
{
    if (canif == NULL || !canif->initialized)
    {
        return CANIF_ERR_STATE;
    }

    if (mode != CANIF_PDU_MODE_OFFLINE &&
        mode != CANIF_PDU_MODE_TX_OFFLINE &&
        mode != CANIF_PDU_MODE_ONLINE)
    {
        return CANIF_ERR_MODE;
    }

    canif_port_lock();
    canif->pdu_mode = mode;
    canif_port_unlock();

    return CANIF_OK;
}

/**
 * @brief 启动或停止控制器
 *
 * @param canif CanIf 实例指针
 * @param mode 目标控制器模式
 * @return CANIF_OK 成功；CANIF_ERR_STATE 实例未初始化或 bus-off 期间拒绝启动；
 *         CANIF_ERR_MODE 模式无效；CANIF_ERR_UNSUPPORTED port 不支持控制器启停；
 *         CANIF_ERR_DRIVER port 操作失败
 */
int canif_set_controller_mode(canif_t *canif, canif_controller_mode_t mode)
{
    canif_state_t state;
    int ret;

    if (canif == NULL || !canif->initialized)
    {
        return CANIF_ERR_STATE;
    }

    /* port 未实现控制器启停 */
    if (canif->port->ops->set_controller == NULL)
    {
        return CANIF_ERR_UNSUPPORTED;
    }

    /* 启动分支：bus-off 期间由恢复流程接管 */
    if (mode == CANIF_CONTROLLER_STARTED)
    {
        canif_port_lock();
        state = canif->state;
        canif_port_unlock();

        /* 已启动，无需重复调用 port */
        if (state == CANIF_STATE_STARTED)
        {
            return CANIF_OK;
        }

        /* bus-off 期间由恢复流程接管，不接受手动启动 */
        if (state == CANIF_STATE_BUS_OFF)
        {
            return CANIF_ERR_STATE;
        }

        ret = canif->port->ops->set_controller(canif->port->ctx, 1);
        /* port 启动成功后同步 core 状态 */
        if (ret == CANIF_PORT_OK)
        {
            canif_port_lock();
            canif->state = CANIF_STATE_STARTED;
            canif_port_unlock();
            return CANIF_OK;
        }

        return CANIF_ERR_DRIVER;
    }

    /* 停止分支：从 STARTED/BUS_OFF 切到 STOPPED */
    if (mode == CANIF_CONTROLLER_STOPPED)
    {
        canif_port_lock();
        state = canif->state;
        canif_port_unlock();

        /* 已停止，幂等返回 */
        if (state == CANIF_STATE_STOPPED)
        {
            return CANIF_OK;
        }

        ret = canif->port->ops->set_controller(canif->port->ctx, 0);
        /* port 停止成功后同步 core 状态 */
        if (ret == CANIF_PORT_OK)
        {
            canif_port_lock();
            canif->state = CANIF_STATE_STOPPED;
            canif_port_unlock();
            return CANIF_OK;
        }

        return CANIF_ERR_DRIVER;
    }

    return CANIF_ERR_MODE;
}

/**
 * @brief 设置收发器模式
 *
 * @param canif CanIf 实例指针
 * @param mode 目标收发器模式
 * @return CANIF_OK 成功；CANIF_ERR_STATE 实例未初始化；CANIF_ERR_UNSUPPORTED 未配置收发器；
 *         CANIF_ERR_MODE 模式无效；CANIF_ERR_DRIVER 收发器操作失败
 */
int canif_set_transceiver_mode(canif_t *canif, canif_trcv_mode_t mode)
{
    int ret;

    if (canif == NULL || !canif->initialized)
    {
        return CANIF_ERR_STATE;
    }

    /* 未配置收发器时返回 unsupported */
    if (canif->config->trcv == NULL ||
        canif->config->trcv->ops == NULL ||
        canif->config->trcv->ops->set_mode == NULL)
    {
        return CANIF_ERR_UNSUPPORTED;
    }

    if (mode != CANIF_TRCV_MODE_NORMAL &&
        mode != CANIF_TRCV_MODE_STANDBY &&
        mode != CANIF_TRCV_MODE_SLEEP)
    {
        return CANIF_ERR_MODE;
    }

    ret = canif->config->trcv->ops->set_mode(canif->config->trcv->ctx, mode);
    return (ret == CANIF_PORT_OK) ? CANIF_OK : CANIF_ERR_DRIVER;
}

/**
 * @brief 设置硬件接收过滤器
 *
 * @param canif CanIf 实例指针
 * @param filter 过滤器指针
 * @return CANIF_OK 成功；CANIF_ERR_PARAM 实例未初始化或 filter 为空；
 *         CANIF_ERR_UNSUPPORTED port 不支持硬件过滤器；CANIF_ERR_DRIVER port 操作失败
 */
int canif_set_filter(canif_t *canif, const canif_port_filter_t *filter)
{
    int ret;

    if (canif == NULL || filter == NULL || !canif->initialized)
    {
        return CANIF_ERR_PARAM;
    }

    /* port 不支持硬件过滤器时由 PDU 表继续做软件过滤 */
    if (canif->port->ops->set_filter == NULL)
    {
        return CANIF_ERR_UNSUPPORTED;
    }

    ret = canif->port->ops->set_filter(canif->port->ctx, filter);
    if (ret == CANIF_PORT_OK)
    {
        return CANIF_OK;
    }

    /* port 明确不支持时保留 UNSUPPORTED，其余按驱动错误 */
    if (ret == CANIF_PORT_UNSUPPORTED)
    {
        return CANIF_ERR_UNSUPPORTED;
    }

    return CANIF_ERR_DRIVER;
}

/**
 * @brief 向 CanIf 注入一帧接收数据
 *
 * @param canif CanIf 实例指针
 * @param frame 接收帧指针
 */
void canif_rx_indication(canif_t *canif, const canif_port_frame_t *frame)
{
    const canif_rx_pdu_t *pdu;
    canif_state_t state;
    canif_pdu_mode_t mode;
    uint16_t index;

    if (canif == NULL || frame == NULL || !canif->initialized || canif->config == NULL)
    {
        return;
    }

    if (frame->dlc > CANIF_PORT_MAX_DLC)
    {
        return;
    }

    state = canif->state;
    mode = canif->pdu_mode;

    /* 控制器未启动时丢弃接收帧 */
    if (state != CANIF_STATE_STARTED)
    {
        return;
    }

    /* 过滤顺序：ID 类型 -> PDU 模式 -> ID/掩码 -> DLC；
     * 同一帧允许匹配多个 PDU，按表顺序全部回调。 */
    for (index = 0; index < canif->config->rx_count; index++)
    {
        pdu = &canif->config->rx_table[index];

        if (pdu->handler == NULL)
        {
            continue;
        }

        if (pdu->id_type != frame->id_type)
        {
            continue;
        }

        /* always_on 的 PDU 在 OFFLINE 模式下仍可接收 */
        if (!pdu->always_on && mode == CANIF_PDU_MODE_OFFLINE)
        {
            continue;
        }

        if ((frame->id & pdu->can_mask) != pdu->can_id)
        {
            continue;
        }

        /* dlc 为 0 表示不校验，非 0 要求精确匹配 */
        if (pdu->dlc != 0 && frame->dlc != pdu->dlc)
        {
            continue;
        }

        pdu->handler(pdu->user_data, frame);
    }
}

/**
 * @brief 通知 CanIf 控制器进入 bus-off
 *
 * @param canif CanIf 实例指针
 */
void canif_controller_bus_off(canif_t *canif)
{
    if (canif == NULL || !canif->initialized)
    {
        return;
    }

    canif_port_lock();

    /* 只在首次进入 bus-off 时记录时间和次数 */
    if (canif->state != CANIF_STATE_BUS_OFF)
    {
        canif->state = CANIF_STATE_BUS_OFF;
        canif->bus_off_ms = canif_port_get_ms();
        canif->bus_off_count++;
    }

    canif_port_unlock();
}

/****************************************************************************/
/*                          Static Functions                                */
/****************************************************************************/

/**
 * @brief CanIf 后台任务
 *
 * @param arg CanIf 实例指针
 */
static void canif_task(void *arg)
{
    canif_t *canif;
    canif_port_frame_t frame;
    uint16_t tx_processed;
    int ret;

    canif = (canif_t *)arg;

    /* 先收帧，再处理总线状态，最后尽量排空 Tx 队列 */
    while (1)
    {
        ret = canif->port->ops->receive(canif->port->ctx, &frame, CANIF_RX_TIMEOUT_MS);
        if (ret > 0)
        {
            canif_rx_indication(canif, &frame);
        }
        else if (ret < 0)
        {
            canif_port_delay(1);
        }

        canif_bus_service(canif);

        tx_processed = 0;
        while (tx_processed < CANIF_TX_QUEUE_SIZE &&
               canif_tx_process(canif) == 1)
        {
            tx_processed++;
        }
    }
}

/**
 * @brief 校验配置表中的 PDU 参数
 *
 * @param config 配置表指针
 * @return CANIF_OK 成功；CANIF_ERR_PARAM 配置表或 PDU 参数无效
 */
static int canif_validate_config(const canif_config_t *config)
{
    uint32_t id_limit;
    uint16_t index;

    if ((config->rx_count > 0 && config->rx_table == NULL) ||
        (config->tx_count > 0 && config->tx_table == NULL))
    {
        return CANIF_ERR_PARAM;
    }

    for (index = 0; index < config->rx_count; index++)
    {
        if (config->rx_table[index].id_type == CANIF_PORT_ID_STANDARD)
        {
            id_limit = 0x7FFU;
        }
        else if (config->rx_table[index].id_type == CANIF_PORT_ID_EXTENDED)
        {
            id_limit = 0x1FFFFFFFU;
        }
        else
        {
            return CANIF_ERR_PARAM;
        }

        if (config->rx_table[index].can_id > id_limit ||
            config->rx_table[index].dlc > CANIF_PORT_MAX_DLC)
        {
            return CANIF_ERR_PARAM;
        }
    }

    for (index = 0; index < config->tx_count; index++)
    {
        if (config->tx_table[index].id_type == CANIF_PORT_ID_STANDARD)
        {
            id_limit = 0x7FFU;
        }
        else if (config->tx_table[index].id_type == CANIF_PORT_ID_EXTENDED)
        {
            id_limit = 0x1FFFFFFFU;
        }
        else
        {
            return CANIF_ERR_PARAM;
        }

        if (config->tx_table[index].can_id > id_limit ||
            config->tx_table[index].dlc > CANIF_PORT_MAX_DLC)
        {
            return CANIF_ERR_PARAM;
        }
    }

    return CANIF_OK;
}

/**
 * @brief 处理一次 Tx 队列
 *
 * @param canif CanIf 实例指针
 * @note confirm 回调在 CanIf 后台任务上下文执行。
 * @return 1 已处理一帧，0 队列为空或控制器忙
 */
static int canif_tx_process(canif_t *canif)
{
    const canif_tx_pdu_t *pdu;
    canif_tx_request_t request;
    int ret;

    /* 队列为空则没有待发送帧 */
    if (canif_tx_peek(canif, &request) != 0)
    {
        return 0;
    }

    /* 发送期间不持锁；成功或失败后再 pop，忙则保留请求下轮重试 */
    ret = canif->port->ops->send(canif->port->ctx, &request.frame, CANIF_TX_TIMEOUT_MS);
    if (ret == CANIF_PORT_BUSY)
    {
        /* 控制器忙，保留请求，下轮继续重试 */
        return 0;
    }

    canif_tx_pop(canif);

    /* 原始帧没有 PDU 回调，只有 PDU 请求需要 confirm */
    if (request.has_pdu)
    {
        pdu = canif_find_tx_pdu(canif, request.pdu_id);
        if (pdu != NULL && pdu->confirm != NULL)
        {
            /* port 返回成功则 CANIF_OK，其余统一按驱动错误回调 */
            pdu->confirm(pdu->user_data, request.pdu_id,
                         (ret == CANIF_PORT_OK) ? CANIF_OK : CANIF_ERR_DRIVER);
        }
    }

    return 1;
}

/**
 * @brief 将发送请求压入 Tx 队列
 *
 * @param canif CanIf 实例指针
 * @param request 发送请求指针
 * @return CANIF_OK 成功；CANIF_ERR_BUSY 发送队列已满
 */
static int canif_tx_push(canif_t *canif, const canif_tx_request_t *request)
{
    canif_port_lock();

    /* 队列满时丢弃新请求，由上层重试 */
    if (canif->tx_count >= CANIF_TX_QUEUE_SIZE)
    {
        canif->tx_dropped++;
        canif_port_unlock();
        return CANIF_ERR_BUSY;
    }

    canif->tx_queue[canif->tx_head] = *request;
    canif->tx_head = (uint16_t)((canif->tx_head + 1U) % CANIF_TX_QUEUE_SIZE);
    canif->tx_count++;

    canif_port_unlock();

    return CANIF_OK;
}

/**
 * @brief 查看 Tx 队列头部请求
 *
 * @param canif CanIf 实例指针
 * @param request 输出请求指针
 * @return 0 成功，-1 队列为空
 */
static int canif_tx_peek(canif_t *canif, canif_tx_request_t *request)
{
    int ret;

    canif_port_lock();

    if (canif->tx_count == 0)
    {
        ret = -1;
    }
    else
    {
        *request = canif->tx_queue[canif->tx_tail];
        ret = 0;
    }

    canif_port_unlock();

    return ret;
}

/**
 * @brief 弹出 Tx 队列头部请求
 *
 * @param canif CanIf 实例指针
 */
static void canif_tx_pop(canif_t *canif)
{
    canif_port_lock();

    if (canif->tx_count > 0)
    {
        canif->tx_tail = (uint16_t)((canif->tx_tail + 1U) % CANIF_TX_QUEUE_SIZE);
        canif->tx_count--;
    }

    canif_port_unlock();
}

/**
 * @brief 按 PDU 编号查找 Tx PDU
 *
 * @param canif CanIf 实例指针
 * @param pdu_id Tx PDU 编号
 * @return PDU 指针，未找到返回 NULL
 */
static const canif_tx_pdu_t *canif_find_tx_pdu(canif_t *canif, uint8_t pdu_id)
{
    uint16_t index;

    /* 配置表为空时无法查找 PDU */
    if (canif->config == NULL || canif->config->tx_table == NULL)
    {
        return NULL;
    }

    for (index = 0; index < canif->config->tx_count; index++)
    {
        if (canif->config->tx_table[index].pdu_id == pdu_id)
        {
            return &canif->config->tx_table[index];
        }
    }

    return NULL;
}

/**
 * @brief 处理 bus-off 检测与恢复
 *
 * @param canif CanIf 实例指针
 */
static void canif_bus_service(canif_t *canif)
{
    canif_port_status_t port_status;
    uint32_t now;
    int ret;

    /* port 支持状态读取时轮询 bus-off */
    if (canif->port->ops->get_status != NULL)
    {
        (void)memset(&port_status, 0, sizeof(port_status));

        if (canif->port->ops->get_status(canif->port->ctx, &port_status) == CANIF_PORT_OK)
        {
            /* port 报告 bus-off 且 core 尚未记录时，更新 core 状态 */
            if (port_status.state == CANIF_PORT_STATE_BUS_OFF &&
                canif->state != CANIF_STATE_BUS_OFF)
            {
                canif_controller_bus_off(canif);
            }
        }
    }

    /* 非 bus-off 状态不需要恢复 */
    if (canif->state != CANIF_STATE_BUS_OFF)
    {
        return;
    }

    /* 按 CANIF_RECOVERY_POLL_MS 的节奏尝试 bus-off 恢复 */
    if (canif->port->ops->recover == NULL)
    {
        return;
    }

    now = canif_port_get_ms();
    if ((now - canif->bus_off_ms) < CANIF_RECOVERY_POLL_MS)
    {
        return;
    }

    ret = canif->port->ops->recover(canif->port->ctx, CANIF_RECOVERY_TIMEOUT_MS);
    if (ret == CANIF_PORT_OK)
    {
        /* 恢复完成，core 状态回到 STARTED */
        canif_port_lock();
        canif->state = CANIF_STATE_STARTED;
        canif_port_unlock();
    }

    canif->bus_off_ms = now;
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
