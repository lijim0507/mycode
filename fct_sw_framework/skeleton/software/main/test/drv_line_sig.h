#ifndef __DRV_LINE_SIG_H
#define __DRV_LINE_SIG_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @brief 初始化产线结果两线，并置空闲电平 H、H
 *
 * 两线都是推挽输出，引脚见 common/board.h 的 DRV_LINE_SIG_* 宏。
 *
 * @return 0 成功；负值失败
 */
int32_t drv_line_sig_init(void);

/**
 * @brief 把本轮判定结果输出到产线两线
 *
 * OK 为 L,H，NG 为 H,L；两线互斥低有效，判定后保持到本轮结束。
 *
 * @param pass true 输出 OK；false 输出 NG
 *
 * @note 只有 app_test 调本函数，写两线的时机是结束本轮时，测试中途不改线。
 */
void drv_line_sig_set_result(bool pass);

/**
 * @brief 两线回到空闲电平 H、H
 *
 * 表示当前没有有效结果：上电、开新一轮、未判定就结束时都用它。
 */
void drv_line_sig_set_idle(void);

#ifdef __cplusplus
}
#endif

#endif /* __DRV_LINE_SIG_H */
