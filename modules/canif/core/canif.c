/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
#include "canif.h"
#include "canif_port.h"

#include <stddef.h>
#include <stdint.h>

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* 已发出但未确认的 Tx PDU 队列深度 */
#define CANIF_TX_RING_SIZE    8

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                         Prototypes Of Local Functions                    */
/****************************************************************************/

static void canif_rx_task(void *arg);
static void canif_tx_confirm_one(int result);
static void canif_bus_service(uint32_t events);
static int  canif_tx_ring_push(uint8_t pdu_id);
static int  canif_tx_ring_pop(uint8_t *pdu_id);
static void canif_tx_ring_drop_last(void);
static const canif_tx_pdu_t *canif_find_tx_pdu(uint8_t pdu_id);

/****************************************************************************/
/*                         Global Variables                                 */
/****************************************************************************/

static const can_port_driver_t *g_can_driver;

/* PDU 表由应用持有，生命周期必须覆盖 canif 的整个运行期 */
static const canif_rx_pdu_t *g_rx_table;
static uint8_t               g_rx_count;
static const canif_tx_pdu_t *g_tx_table;
static uint8_t               g_tx_count;

static canif_state_t         g_state;
static canif_pdu_mode_t      g_pdu_mode;
static uint32_t              g_bus_off_ms;

static uint8_t g_tx_ring[CANIF_TX_RING_SIZE];
static uint8_t g_tx_head;
static uint8_t g_tx_tail;

/****************************************************************************/
/*                         Exported Functions                               */
/****************************************************************************/

int canif_init(const canif_config_t *config)
{
    if (g_state != CANIF_STATE_STOPPED)
    {
        return CANIF_OK;
    }

    if (config != NULL)
    {
        if ((config->rx_count > 0 && config->rx_table == NULL) ||
            (config->tx_count > 0 && config->tx_table == NULL))
        {
            return CANIF_ERR_MODE;
        }

        g_rx_table = config->rx_table;
        g_rx_count = config->rx_count;
        g_tx_table = config->tx_table;
        g_tx_count = config->tx_count;
    }
    else
    {
        g_rx_table = NULL;
        g_rx_count = 0;
        g_tx_table = NULL;
        g_tx_count = 0;
    }

    g_can_driver = canif_port_get_driver();
    if (g_can_driver == NULL || g_can_driver->init == NULL)
    {
        return CANIF_ERR_STATE;
    }

    if (g_can_driver->init() != 0)
    {
        g_can_driver = NULL;
        return CANIF_ERR_DRIVER;
    }

    g_pdu_mode   = CANIF_PDU_MODE_ONLINE;
    g_bus_off_ms = 0;
    g_tx_head    = 0;
    g_tx_tail    = 0;
    g_state      = CANIF_STATE_STARTED;

    if (canif_port_task_create(canif_rx_task, NULL, "canif_rx",
                               CANIF_RX_TASK_STACK, CANIF_RX_TASK_PRIO) != 0)
    {
        g_state = CANIF_STATE_STOPPED;

        if (g_can_driver->deinit != NULL)
        {
            (void)g_can_driver->deinit();
        }

        g_can_driver = NULL;
        return CANIF_ERR_DRIVER;
    }

    return CANIF_OK;
}


int canif_transmit(uint8_t pdu_id, const uint8_t *data, uint8_t len)
{
    const canif_tx_pdu_t *pdu;
    int  ret;
    int  pushed;

    if (g_can_driver == NULL)
    {
        return CANIF_ERR_STATE;
    }

    pdu = canif_find_tx_pdu(pdu_id);
    if (pdu == NULL)
    {
        return CANIF_ERR_PDU;
    }

    canif_port_lock();

    if (g_state != CANIF_STATE_STARTED)
    {
        canif_port_unlock();
        return CANIF_ERR_STATE;
    }

    if (!pdu->always_on && g_pdu_mode != CANIF_PDU_MODE_ONLINE)
    {
        canif_port_unlock();
        return CANIF_ERR_MODE;
    }

    /* 先登记再发送：确认事件到达时队列里已有对应条目；队满只丢失确认 */
    pushed = (canif_tx_ring_push(pdu_id) == 0);

    ret = g_can_driver->send(pdu->can_id, data, len);
    if (ret != 0 && pushed)
    {
        /* 帧未发出，撤销刚登记的条目，避免后续确认错位 */
        canif_tx_ring_drop_last();
    }

    canif_port_unlock();

    return (ret == 0) ? CANIF_OK : CANIF_ERR_DRIVER;
}


const can_port_driver_t *canif_get_transport(void)
{
    return g_can_driver;
}


canif_state_t canif_get_state(void)
{
    return g_state;
}


int canif_set_pdu_mode(canif_pdu_mode_t mode)
{
    if (mode != CANIF_PDU_MODE_OFFLINE &&
        mode != CANIF_PDU_MODE_TX_OFFLINE &&
        mode != CANIF_PDU_MODE_ONLINE)
    {
        return CANIF_ERR_MODE;
    }

    canif_port_lock();
    g_pdu_mode = mode;
    canif_port_unlock();

    return CANIF_OK;
}


int canif_set_controller_mode(canif_controller_mode_t mode)
{
    int ret = CANIF_ERR_MODE;

    if (g_can_driver == NULL)
    {
        return CANIF_ERR_STATE;
    }

    if (mode == CANIF_CONTROLLER_STARTED)
    {
        if (g_state == CANIF_STATE_STARTED)
        {
            return CANIF_OK;
        }

        /* bus-off 期间由恢复流程接管，不接受外部启动 */
        if (g_state == CANIF_STATE_BUS_OFF)
        {
            return CANIF_ERR_STATE;
        }

        ret = canif_port_set_controller(1);
        if (ret == 0)
        {
            g_state = CANIF_STATE_STARTED;
        }
    }
    else if (mode == CANIF_CONTROLLER_STOPPED)
    {
        if (g_state == CANIF_STATE_STOPPED)
        {
            return CANIF_OK;
        }

        ret = canif_port_set_controller(0);
        if (ret == 0)
        {
            g_state = CANIF_STATE_STOPPED;
        }
    }
    else
    {
        return CANIF_ERR_MODE;
    }

    return (ret == 0) ? CANIF_OK : CANIF_ERR_DRIVER;
}


void canif_rx_indication(uint32_t id, const uint8_t *data, uint8_t len)
{
    const canif_rx_pdu_t *pdu;
    uint8_t i;

    if (g_state != CANIF_STATE_STARTED)
    {
        return;
    }

    for (i = 0; i < g_rx_count; i++)
    {
        pdu = &g_rx_table[i];

        if (pdu->handler == NULL)
        {
            continue;
        }

        if (!pdu->always_on && g_pdu_mode == CANIF_PDU_MODE_OFFLINE)
        {
            continue;
        }

        if ((id & pdu->can_mask) == pdu->can_id)
        {
            pdu->handler(id, data, len);
        }
    }
}


void canif_controller_bus_off(void)
{
    canif_port_lock();
    g_state      = CANIF_STATE_BUS_OFF;
    g_bus_off_ms = canif_port_get_ms();
    canif_port_unlock();
}

/****************************************************************************/
/*                         Static Functions                                 */
/****************************************************************************/

static const canif_tx_pdu_t *canif_find_tx_pdu(uint8_t pdu_id)
{
    uint8_t i;

    for (i = 0; i < g_tx_count; i++)
    {
        if (g_tx_table[i].pdu_id == pdu_id)
        {
            return &g_tx_table[i];
        }
    }

    return NULL;
}


/* 以下三个环形队列辅助函数由调用者持锁 */
static int canif_tx_ring_push(uint8_t pdu_id)
{
    if (((g_tx_head + 1U) % CANIF_TX_RING_SIZE) == g_tx_tail)
    {
        return -1;
    }

    g_tx_ring[g_tx_head] = pdu_id;
    g_tx_head = (uint8_t)((g_tx_head + 1U) % CANIF_TX_RING_SIZE);

    return 0;
}


static int canif_tx_ring_pop(uint8_t *pdu_id)
{
    if (g_tx_tail == g_tx_head)
    {
        return -1;
    }

    *pdu_id   = g_tx_ring[g_tx_tail];
    g_tx_tail = (uint8_t)((g_tx_tail + 1U) % CANIF_TX_RING_SIZE);

    return 0;
}


static void canif_tx_ring_drop_last(void)
{
    if (g_tx_tail != g_tx_head)
    {
        g_tx_head = (uint8_t)((g_tx_head + CANIF_TX_RING_SIZE - 1U) %
                              CANIF_TX_RING_SIZE);
    }
}


static void canif_tx_confirm_one(int result)
{
    const canif_tx_pdu_t *pdu;
    uint8_t pdu_id;

    canif_port_lock();

    if (canif_tx_ring_pop(&pdu_id) != 0)
    {
        canif_port_unlock();
        return;
    }

    canif_port_unlock();

    pdu = canif_find_tx_pdu(pdu_id);
    if (pdu != NULL && pdu->confirm != NULL)
    {
        pdu->confirm(pdu_id, result);
    }
}


static void canif_bus_service(uint32_t events)
{
    uint32_t now;

    if ((events & CANIF_PORT_EVENT_BUS_OFF) && g_state != CANIF_STATE_BUS_OFF)
    {
        canif_controller_bus_off();
    }

    if (g_state != CANIF_STATE_BUS_OFF)
    {
        return;
    }

    now = canif_port_get_ms();
    if ((now - g_bus_off_ms) < CANIF_RECOVERY_POLL_MS)
    {
        return;
    }

    if (canif_port_recover() == 0)
    {
        canif_port_lock();
        g_state = CANIF_STATE_STARTED;
        canif_port_unlock();
    }

    g_bus_off_ms = now;
}


static void canif_rx_task(void *arg)
{
    uint32_t id;
    uint8_t  data[8];
    uint8_t  len;
    uint32_t events;

    (void)arg;

    while (1)
    {
        if (g_can_driver->receive(&id, data, &len, CANIF_RX_TIMEOUT_MS))
        {
            canif_rx_indication(id, data, len);
        }

        events = canif_port_take_events();

        if (events & CANIF_PORT_EVENT_TX_OK)
        {
            canif_tx_confirm_one(CANIF_OK);
        }

        if (events & CANIF_PORT_EVENT_TX_FAIL)
        {
            canif_tx_confirm_one(-1);
        }

        canif_bus_service(events);
    }
}

/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
