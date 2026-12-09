/****************************************************************************/
/*								Includes									*/
/****************************************************************************/
#include "foc_control.h"

#include <math.h>
#include <stddef.h>

/****************************************************************************/
/*								Macros										*/
/****************************************************************************/

/****************************************************************************/
/*								Typedefs									*/
/****************************************************************************/

/****************************************************************************/
/*						Prototypes Of Local Functions						*/
/****************************************************************************/
static float foc_control_clamp(float value, float lower, float upper);

/****************************************************************************/
/*							Global Variables								*/
/****************************************************************************/

/****************************************************************************/
/*							Exported Functions    						    */
/****************************************************************************/

/**
 * @brief  初始化 PI 控制器
 * @param  pi      控制器实例
 * @param  kp      比例系数
 * @param  ki      积分系数（单位：1/s）
 * @param  out_min 输出下限
 * @param  out_max 输出上限
 * @return 0: 成功, -1: pi 为 NULL
 */
int foc_pi_init(foc_pi_t *pi, float kp, float ki, float out_min, float out_max)
{
    float tmp;

    if (pi == NULL)
    {
        return -1;
    }

    pi->kp = isfinite(kp) ? kp : 0.0f;
    pi->ki = isfinite(ki) ? ki : 0.0f;

    if (!isfinite(out_min))
    {
        out_min = 0.0f;
    }
    if (!isfinite(out_max))
    {
        out_max = 0.0f;
    }
    if (out_min > out_max)
    {
        tmp     = out_min;
        out_min = out_max;
        out_max = tmp;
    }

    pi->out_min  = out_min;
    pi->out_max  = out_max;
    pi->integral = 0.0f;
    return 0;
}

/**
 * @brief  清零 PI 积分项
 * @param  pi 控制器实例
 */
void foc_pi_reset(foc_pi_t *pi)
{
    if (pi == NULL)
    {
        return;
    }

    pi->integral = 0.0f;
}

/**
 * @brief  执行一次 PI 运算
 * @param  pi    控制器实例
 * @param  error 误差（给定 - 反馈）
 * @param  dt_s  采样周期（s）
 * @return 限幅后的输出；参数非法时返回 0
 */
float foc_pi_update(foc_pi_t *pi, float error, float dt_s)
{
    float proportional;
    float integral;
    float output;

    if (pi == NULL || !isfinite(error) || !isfinite(dt_s) || dt_s <= 0.0f)
    {
        return 0.0f;
    }

    proportional = pi->kp * error;
    integral     = pi->integral + pi->ki * error * dt_s;
    integral     = foc_control_clamp(integral, pi->out_min, pi->out_max);
    output       = proportional + integral;

    if (output > pi->out_max)
    {
        output = pi->out_max;
        if (error > 0.0f)
        {
            integral = pi->integral;
        }
    }
    else if (output < pi->out_min)
    {
        output = pi->out_min;
        if (error < 0.0f)
        {
            integral = pi->integral;
        }
    }

    pi->integral = integral;
    return output;
}

/**
 * @brief  初始化 dq 电流环
 * @param  loop   电流环实例
 * @param  kp     电流环比例系数
 * @param  ki     电流环积分系数（单位：1/s）
 * @param  config FOC 配置，允许为 NULL
 * @return 0: 成功, -1: 参数错误
 */
int foc_current_loop_init(foc_current_loop_t *loop, float kp, float ki,
                          const foc_config_t *config)
{
    float            vbus;
    foc_modulation_t modulation;
    float            max_voltage;

    if (loop == NULL)
    {
        return -1;
    }

    vbus = (config != NULL && isfinite(config->vbus) && config->vbus > 0.0f)
           ? config->vbus
           : FOC_DEFAULT_VBUS;
    modulation = (config != NULL && (config->modulation == FOC_MODULATION_SPWM ||
                                     config->modulation == FOC_MODULATION_SVPWM))
                 ? config->modulation
                 : FOC_DEFAULT_MODULATION;

    max_voltage = foc_max_voltage(vbus, modulation);

    loop->vbus        = vbus;
    loop->max_voltage = max_voltage;

    if (foc_pi_init(&loop->id, kp, ki, -max_voltage, max_voltage) != 0)
    {
        return -1;
    }

    if (foc_pi_init(&loop->iq, kp, ki, -max_voltage, max_voltage) != 0)
    {
        return -1;
    }

    return 0;
}

/**
 * @brief  清零电流环积分项
 * @param  loop 电流环实例
 */
void foc_current_loop_reset(foc_current_loop_t *loop)
{
    if (loop == NULL)
    {
        return;
    }

    foc_pi_reset(&loop->id);
    foc_pi_reset(&loop->iq);
}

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
 */
void foc_current_loop_update(foc_current_loop_t *loop,
                             float id_ref, float iq_ref,
                             float id_meas, float iq_meas,
                             float dt_s,
                             float *ud, float *uq)
{
    float ud_out;
    float uq_out;

    if (loop == NULL || ud == NULL || uq == NULL)
    {
        return;
    }

    ud_out = foc_pi_update(&loop->id, id_ref - id_meas, dt_s);
    uq_out = foc_pi_update(&loop->iq, iq_ref - iq_meas, dt_s);

    foc_limit_voltage(&ud_out, &uq_out, loop->max_voltage);

    *ud = ud_out;
    *uq = uq_out;
}

/****************************************************************************/
/*							Static Functions    						    */
/****************************************************************************/

/**
 * @brief  浮点钳位
 * @param  value 输入值
 * @param  lower 下限
 * @param  upper 上限
 * @return 钳位后的值
 */
static float foc_control_clamp(float value, float lower, float upper)
{
    if (value < lower)
    {
        return lower;
    }
    if (value > upper)
    {
        return upper;
    }

    return value;
}

/****************************************************************************/
/*								EOF											*/
/****************************************************************************/
