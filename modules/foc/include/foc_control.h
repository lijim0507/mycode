
#ifndef __FOC_CONTROL_H_
#define __FOC_CONTROL_H_
/****************************************************************************/
/*								Includes									*/
/****************************************************************************/
#include <stdint.h>

#include "foc.h"

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*								Macros										*/
/****************************************************************************/

/****************************************************************************/
/*								Typedefs									*/
/****************************************************************************/

/**
 * @brief 带输出限幅与抗饱和的 PI 控制器
 */
typedef struct
{
    float kp;           /**< 比例系数 */
    float ki;           /**< 积分系数（单位：1/s） */
    float out_min;      /**< 输出下限 */
    float out_max;      /**< 输出上限 */
    float integral;     /**< 积分项累计值 */
} foc_pi_t;

/**
 * @brief dq 轴电流环（双 PI + 电压圆限幅）
 * @note  电流采样由使用方完成，本结构只负责由给定与反馈计算 Ud/Uq。
 */
typedef struct
{
    foc_pi_t id;            /**< d 轴电流 PI */
    foc_pi_t iq;            /**< q 轴电流 PI */
    float    vbus;          /**< 母线电压（V） */
    float    max_voltage;   /**< 电压矢量幅值上限（V） */
} foc_current_loop_t;

/****************************************************************************/
/*						Exproted Variables								*/
/****************************************************************************/

/****************************************************************************/
/*						Exproted Functions								*/
/****************************************************************************/

/**
 * @brief  初始化 PI 控制器
 * @param  pi      控制器实例
 * @param  kp      比例系数
 * @param  ki      积分系数（单位：1/s）
 * @param  out_min 输出下限
 * @param  out_max 输出上限（小于 out_min 时自动交换）
 * @return 0: 成功, -1: pi 为 NULL
 * @note   积分项清零。
 */
int   foc_pi_init(foc_pi_t *pi, float kp, float ki, float out_min, float out_max);
/**
 * @brief  清零 PI 积分项
 * @param  pi 控制器实例
 */
void  foc_pi_reset(foc_pi_t *pi);
/**
 * @brief  执行一次 PI 运算
 * @param  pi    控制器实例
 * @param  error 误差（给定 - 反馈）
 * @param  dt_s  采样周期（s），必须大于 0
 * @return 限幅后的输出；参数非法时返回 0
 * @note   采用条件积分抗饱和：输出饱和且误差继续加深饱和时停止积分。
 */
float foc_pi_update(foc_pi_t *pi, float error, float dt_s);

/**
 * @brief  初始化 dq 电流环
 * @param  loop   电流环实例
 * @param  kp     电流环比例系数
 * @param  ki     电流环积分系数（单位：1/s）
 * @param  config FOC 配置，允许为 NULL（使用默认母线电压与调制方式）
 * @return 0: 成功, -1: 参数错误
 * @note   两轴 PI 输出限幅均为 ±max_voltage，max_voltage 由调制方式决定。
 */
int   foc_current_loop_init(foc_current_loop_t *loop, float kp, float ki,
                            const foc_config_t *config);
/**
 * @brief  清零电流环积分项
 * @param  loop 电流环实例
 */
void  foc_current_loop_reset(foc_current_loop_t *loop);
/**
 * @brief  执行一次 dq 电流环运算
 * @param  loop    电流环实例
 * @param  id_ref  d 轴电流给定（A）
 * @param  iq_ref  q 轴电流给定（A）
 * @param  id_meas d 轴电流反馈（A）
 * @param  iq_meas q 轴电流反馈（A）
 * @param  dt_s    控制周期（s）
 * @param  ud      输出 d 轴电压（V）
 * @param  uq      输出 q 轴电压（V）
 * @note   输出为 (ud, uq)，经过电压圆限幅；送入 foc_set_phase_voltage() 时
 *         注意该函数的参数顺序为 (Uq, Ud, angle_el)。
 */
void  foc_current_loop_update(foc_current_loop_t *loop,
                              float id_ref, float iq_ref,
                              float id_meas, float iq_meas,
                              float dt_s,
                              float *ud, float *uq);

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*								EOF											*/
/****************************************************************************/
