#ifndef __COMMON_H_
#define __COMMON_H_
/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
/* 标准库 */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ESP APIs */
#include "esp_log.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

/* FreeRTOS APIs */
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* NimBLE stack APIs */
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "host/util/util.h"
#include "nimble/ble.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*                              Macros                                      */
/****************************************************************************/

/* 日志标签：各 .c 可在包含本头文件前用 #define TAG "xxx" 覆盖 */
#ifndef TAG
#define TAG "NimBLE_GATT_Server"
#endif

/* 广播时使用的设备名 */
#define DEVICE_NAME "NimBLE_GATT"

/****************************************************************************/
/*                              Typedefs                                    */
/****************************************************************************/

/****************************************************************************/
/*                          Exported Variables                              */
/****************************************************************************/

/****************************************************************************/
/*                          Exported Functions                              */
/****************************************************************************/

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
