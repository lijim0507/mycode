
#ifndef __FOC_H_
#define __FOC_H_
/****************************************************************************/
/*								Includes									*/
/****************************************************************************/
#include <stdint.h>
#include <stdbool.h>

#include "foc_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * FOC 数学库（硬件无关部分）：机械角到电角度换算、角度归一化、
 * Clarke/Park 正逆变换、电压圆限幅，以及 dq 电压到三相占空比的下发。
 * 平台驱动由 core 通过 foc_port_get_driver() 获取，调用方不感知硬件。
 */

/****************************************************************************/
/*								Macros										*/
/****************************************************************************/

/****************************************************************************/
/*								Typedefs									*/
/****************************************************************************/

/*
 * FOC 硬件抽象驱动表：由具体平台实现（如 platform/mcu/esp32/esp32s3/foc/esp32_foc_port.c），
 * 在 foc_init() 内部通过 foc_port_get_driver() 获取。
 */
typedef struct foc_driver
{
    /**
     * @brief  初始化平台 PWM 硬件
     * @return 0: 成功, 负值: 失败
     * @note   硬件参数由 port 文件内部的宏定义，不允许通过形参传入。
     */
    int  (*init)(void);
    /**
     * @brief  一次性更新 A/B/C 三相占空比（可选，优先使用）
     * @param  duty_a A 相占空比，0.0f ~ 1.0f
     * @param  duty_b B 相占空比，0.0f ~ 1.0f
     * @param  duty_c C 相占空比，0.0f ~ 1.0f
     * @note   实现应尽量在同一 PWM 周期内锁存三路占空比，避免相电流尖峰。
     */
    void (*write_duty_abc)(float duty_a, float duty_b, float duty_c);
    /**
     * @brief  设置单相 PWM 占空比（可选，write_duty_abc 为空时回退使用）
     * @param  channel    相通道号，0/1/2 分别对应 A/B/C 相
     * @param  duty_cycle 占空比，0.0f ~ 1.0f
     */
    void (*write_duty)(uint8_t channel, float duty_cycle);
    /**
     * @brief  使能或关闭三相桥臂输出（可选）
     * @param  enable true: 使能输出, false: 关闭输出
     * @return 0: 成功, 负值: 失败
     */
    int  (*enable)(bool enable);
    /**
     * @brief  设置互补 PWM 死区时间（可选）
     * @param  deadtime_ns 死区时间（ns）
     * @return 0: 成功, 负值: 失败或平台不支持
     */
    int  (*set_deadtime_ns)(uint32_t deadtime_ns);
    /**
     * @brief  反初始化平台 PWM 硬件
     * @return 0: 成功, 负值: 失败
     */
    int  (*deinit)(void);
} foc_driver_t;

/**
 * @brief FOC 模块级配置
 * @note  极对数、母线电压为电机的电气参数，调制方式为算法选择；
 *        PWM 频率、引脚等硬件参数属于 port 层，不在此结构体中。
 */
typedef struct
{
    uint8_t         pole_pairs;     /**< 极对数，0 表示使用 FOC_DEFAULT_POLE_PAIRS */
    float           vbus;           /**< 母线电压（V），<= 0 表示使用 FOC_DEFAULT_VBUS */
    foc_modulation_t modulation;    /**< 调制方式，非法值回退到 FOC_DEFAULT_MODULATION */
} foc_config_t;

/****************************************************************************/
/*						Exproted Variables								*/
/****************************************************************************/

/****************************************************************************/
/*						Exproted Functions								*/
/****************************************************************************/

/**
 * @brief  初始化 FOC 模块
 * @param  config 模块配置，允许为 NULL（全部使用 foc_config.h 中的默认值）
 * @return 0: 成功, -1: 平台驱动表无效, -2: 平台驱动初始化失败
 * @note   重复调用会先反初始化已初始化的驱动；驱动由 port 层在编译期决定。
 */
int   foc_init(const foc_config_t *config);
/**
 * @brief  反初始化 FOC 模块
 * @return 平台驱动 deinit 的返回值；模块未初始化时返回 0
 * @note   无论驱动 deinit 是否成功，模块内部状态都会复位。
 */
int   foc_deinit(void);
/**
 * @brief  使能或关闭三相桥臂输出
 * @param  enable true: 使能输出, false: 关闭输出
 * @return 0: 成功, -1: 模块未初始化或驱动未实现该接口, 其余为驱动返回值
 */
int   foc_enable(bool enable);
/**
 * @brief  设置互补 PWM 死区时间
 * @param  deadtime_ns 死区时间（ns）
 * @return 0: 成功, -1: 模块未初始化或驱动未实现该接口, 其余为驱动返回值
 */
int   foc_set_deadtime_ns(uint32_t deadtime_ns);

/**
 * @brief  由机械角计算电角度
 * @param  shaft_angle 机械角度（rad）
 * @return 电角度（rad），等于机械角 × 极对数
 * @note   极对数取 foc_init() 传入的配置；未初始化时使用默认极对数。
 */
float foc_electrical_angle(float shaft_angle);
/**
 * @brief  将任意角度归一化到 [0, 2π) 区间
 * @param  angle 输入角度（rad），可为负值或超过 2π
 * @return 归一化后的角度（rad）；输入非有限值时返回 0
 */
float foc_normalize_elect_angle(float angle);
/**
 * @brief  由编码器计数计算电角度
 * @param  counts         编码器累计计数
 * @param  counts_per_rev 编码器每机械圈计数，必须大于 0
 * @param  offset_rad     电角度零位偏置（rad）
 * @param  direction      旋转方向，负值表示反向
 * @return 归一化到 [0, 2π) 的电角度（rad）；参数非法时返回 0
 */
float foc_angle_from_encoder(int32_t counts, float counts_per_rev,
                             float offset_rad, int8_t direction);
/**
 * @brief  Clarke 变换：三相静止坐标系 → 两相静止 αβ 坐标系（等幅值）
 * @param  a     A 相分量
 * @param  b     B 相分量
 * @param  c     C 相分量（三相对称时冗余，函数内部不参与计算）
 * @param  alpha 输出 α 轴分量
 * @param  beta  输出 β 轴分量
 * @note   要求输入满足 a + b + c = 0。
 */
void  foc_clarke_transform(float a, float b, float c, float *alpha, float *beta);
/**
 * @brief  逆 Clarke 变换：两相静止 αβ → 三相静止 abc（等幅值）
 * @param  alpha 输入 α 轴分量
 * @param  beta  输入 β 轴分量
 * @param  a     输出 A 相分量
 * @param  b     输出 B 相分量
 * @param  c     输出 C 相分量
 * @note   输出满足 a + b + c = 0。
 */
void  foc_inv_clarke_transform(float alpha, float beta, float *a, float *b, float *c);
/**
 * @brief  Park 变换：两相静止 αβ → 两相旋转 dq
 * @param  alpha 输入 α 轴分量
 * @param  beta  输入 β 轴分量
 * @param  theta 旋转角（电角度，rad）
 * @param  d     输出 d 轴分量
 * @param  q     输出 q 轴分量
 */
void  foc_park_transform(float alpha, float beta, float theta, float *d, float *q);
/**
 * @brief  逆 Park 变换：两相旋转 dq → 两相静止 αβ
 * @param  d     输入 d 轴分量
 * @param  q     输入 q 轴分量
 * @param  theta 旋转角（电角度，rad）
 * @param  alpha 输出 α 轴分量
 * @param  beta  输出 β 轴分量
 */
void  foc_inv_park_transform(float d, float q, float theta, float *alpha, float *beta);
/**
 * @brief  计算当前调制方式下的线性区电压幅值上限
 * @param  vbus       母线电压（V）
 * @param  modulation 调制方式
 * @return SPWM: Vbus/2；SVPWM: Vbus/√3；vbus 非法时返回 0
 */
float foc_max_voltage(float vbus, foc_modulation_t modulation);
/**
 * @brief  按电压圆限幅，保持 dq 电压矢量方向不变
 * @param  ud          输入/输出 d 轴电压（V）
 * @param  uq          输入/输出 q 轴电压（V）
 * @param  max_voltage 电压矢量幅值上限（V）
 * @note   任一指针为空或输入非有限值时，将输出置 0。
 */
void  foc_limit_voltage(float *ud, float *uq, float max_voltage);
/**
 * @brief  由 dq 轴电压计算三相占空比并下发到平台驱动
 * @param  Uq       q 轴电压（V）
 * @param  Ud       d 轴电压（V）
 * @param  angle_el 电角度（rad）
 * @note   内部依次执行电压圆限幅、角度归一化、逆 Park、逆 Clarke、
 *         SVPWM 零序注入（按配置），最后折算为双极性占空比并下发。
 *         驱动优先使用 write_duty_abc，未实现时回退到逐通道 write_duty。
 */
void  foc_set_phase_voltage(float Uq, float Ud, float angle_el);

/**
 * @brief  获取当前极对数
 * @return 已初始化时返回运行配置，否则返回默认极对数
 */
uint8_t foc_get_pole_pairs(void);
/**
 * @brief  获取当前母线电压
 * @return 已初始化时返回运行配置，否则返回默认母线电压
 */
float foc_get_vbus(void);

#ifdef FOC_SELFTEST
/**
 * @brief  FOC 数学自检（不访问硬件）
 * @return 0: 全部通过, -1: 存在失败项
 * @note   仅在定义 FOC_SELFTEST 时编译，用于上板前验证变换与限幅逻辑。
 */
int foc_selftest(void);
#endif

#ifdef __cplusplus
}
#endif

#endif
/****************************************************************************/
/*								EOF											*/
/****************************************************************************/
