#ifndef __OS_FREERTOS_HEADERS_H_
#define __OS_FREERTOS_HEADERS_H_

/****************************************************************************/
/*                              Includes                                    */
/****************************************************************************/
/* ESP-IDF 将 FreeRTOS 头文件放在 freertos/ 下；裸 FreeRTOS 工程直接使用根目录头文件。 */
#if defined(ESP_PLATFORM)
#include "esp_attr.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
/* ESP-IDF 的 ISR 可能在 IRAM 执行，OS 的 ISR 入口也放入 IRAM，避免 flash 操作期间调用。 */
#define OS_FREERTOS_ISR_ATTR IRAM_ATTR
#else
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#define OS_FREERTOS_ISR_ATTR
#endif

#endif
/****************************************************************************/
/*                              EOF                                         */
/****************************************************************************/
