#ifndef __UDS_SERVICE_H_
#define __UDS_SERVICE_H_

/****************************************************************************/
/*								Includes									*/
/****************************************************************************/
#include "uds.h"
#include "uds_defs.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*								Macros										*/
/****************************************************************************/

/****************************************************************************/
/*								Typedefs									*/
/****************************************************************************/

typedef struct
{
    uint16_t did;
    uint8_t  *data_ptr;
    uint16_t data_len;
    uds_session_t        session_read;
    uds_session_t        session_write;
    uds_security_level_t level_read;
    uds_security_level_t level_write;
} uds_data_identifier_t;

typedef struct
{
    uint16_t              routine_id;
    uds_session_t         session;
    uds_security_level_t  security;
    const char           *name;

    int (*start)(const uint8_t *req_data, uint16_t req_len);
} uds_routine_t;

/****************************************************************************/
/*						Exported Functions								*/
/****************************************************************************/
extern const uds_service_t services_table[UDS_SERVICE_ID_RESERVED_MAX];


/****************************************************************************/
/*						Exported Functions								*/
/****************************************************************************/

/**
 * @brief UDS 0x10 诊断会话控制服务处理函数
 *
 * @param req  请求结构体指针
 * @param resp 响应结构体指针
 * @return uds_handler_result_t 处理结果
 */
uds_handler_result_t uds_diag_session_control(uds_request_t *req, uds_response_t *resp);

/**
 * @brief UDS 0x27 安全访问服务处理函数
 *
 * @param req  请求结构体指针
 * @param resp 响应结构体指针
 * @return uds_handler_result_t 处理结果
 */
uds_handler_result_t uds_security_access(uds_request_t *req, uds_response_t *resp);

/**
 * @brief UDS 0x3E Tester Present 服务处理函数
 *
 * @param req  请求结构体指针
 * @param resp 响应结构体指针
 * @return uds_handler_result_t 处理结果
 */
uds_handler_result_t uds_tester_present(uds_request_t *req, uds_response_t *resp);

/**
 * @brief UDS 0x22 读数据标识符服务处理函数
 *
 * @param req  请求结构体指针
 * @param resp 响应结构体指针
 * @return uds_handler_result_t 处理结果
 */
uds_handler_result_t uds_read_data_by_id(uds_request_t *req, uds_response_t *resp);

/**
 * @brief UDS 0x2E 写数据标识符服务处理函数
 *
 * @param req  请求结构体指针
 * @param resp 响应结构体指针
 * @return uds_handler_result_t 处理结果
 */
uds_handler_result_t uds_write_data_by_id(uds_request_t *req, uds_response_t *resp);

uds_handler_result_t uds_ecu_reset(uds_request_t *req, uds_response_t *resp);
uds_handler_result_t uds_communication_control(uds_request_t *req, uds_response_t *resp);
uds_handler_result_t uds_routine_control(uds_request_t *req, uds_response_t *resp);
uds_handler_result_t uds_request_download(uds_request_t *req, uds_response_t *resp);
uds_handler_result_t uds_transfer_data(uds_request_t *req, uds_response_t *resp);
uds_handler_result_t uds_request_transfer_exit(uds_request_t *req, uds_response_t *resp);
uds_handler_result_t uds_control_dtc_setting(uds_request_t *req, uds_response_t *resp);

/**
 * @brief 通知应用层处理 UDS 0x28 通信控制
 *
 * @param sub_func 0x00=EnableRxTx, 0x01=EnableRxDisableTx, 0x03=DisableRxTx
 * @param comm_type 通信类型
 */
void uds_comm_control(uint8_t sub_func, uint8_t comm_type);

extern const uds_routine_t routine_table[];
extern const uint8_t       routine_table_size;

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*								EOF											*/
/****************************************************************************/
