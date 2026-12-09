/****************************************************************************/
/*								Includes									*/
/****************************************************************************/
#include "foc.h"
#include "foc_port.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>

/****************************************************************************/
/*								Macros										*/
/****************************************************************************/
/* 圆周率与 2π，用于角度归一化 */
#define FOC_PI              3.14159265358979323846f
#define FOC_TWO_PI          (2.0f * FOC_PI)
#define FOC_INV_TWO_PI      (1.0f / FOC_TWO_PI)
/* √3/2 与 1/√3，用于 Clarke 变换与电压限幅 */
#define FOC_INV_SQRT3       0.57735026918962576451f
#define FOC_SQRT3_2         0.86602540378443864676f
/* 双极性调制的零电压占空比 */
#define FOC_DUTY_CENTER     0.5f
/* 浮点零判定阈值 */
#define FOC_EPSILON         1.0e-6f

/****************************************************************************/
/*								Typedefs									*/
/****************************************************************************/

/****************************************************************************/
/*						Prototypes Of Local Functions						*/
/****************************************************************************/
static bool  foc_is_valid(float value);
static float foc_clamp(float value, float lower, float upper);
static void  foc_sin_cos(float angle, float *sin_value, float *cos_value);
static void  foc_write_duty(float duty_a, float duty_b, float duty_c);
#if FOC_USE_LUT
static void  foc_lut_init(void);
#endif

/****************************************************************************/
/*							Global Variables								*/
/****************************************************************************/
/* 当前平台驱动表，由 foc_port_get_driver() 提供 */
static const foc_driver_t *g_driver;
/* 当前运行配置 */
static foc_config_t        g_config;
/* 模块初始化标志 */
static bool                g_initialized;
#if FOC_USE_LUT
/* 正弦查表，初始化时按 FOC_LUT_SIZE 生成 */
static float               g_sin_table[FOC_LUT_SIZE];
static bool                g_lut_ready;
#endif

/****************************************************************************/
/*							Exported Functions    						    */
/****************************************************************************/

/**
 * @brief  初始化 FOC 模块
 * @param  config 模块配置，允许为 NULL（全部使用默认值）
 * @return 0: 成功, -1: 平台驱动表无效, -2: 平台驱动初始化失败
 */
int foc_init(const foc_config_t *config)
{
    const foc_driver_t *driver = foc_port_get_driver();

    if (driver == NULL || driver->init == NULL)
    {
        return -1;
    }
    if (driver->write_duty_abc == NULL && driver->write_duty == NULL)
    {
        return -1;
    }

    if (g_initialized)
    {
        (void)foc_deinit();
    }

    if (driver->init() != 0)
    {
        return -2;
    }

    g_config.pole_pairs = (config != NULL && config->pole_pairs != 0U)
                          ? config->pole_pairs
                          : (uint8_t)FOC_DEFAULT_POLE_PAIRS;
    g_config.vbus = (config != NULL && foc_is_valid(config->vbus) && config->vbus > 0.0f)
                    ? config->vbus
                    : FOC_DEFAULT_VBUS;
    g_config.modulation = (config != NULL && (config->modulation == FOC_MODULATION_SPWM ||
                                              config->modulation == FOC_MODULATION_SVPWM))
                          ? config->modulation
                          : FOC_DEFAULT_MODULATION;

    g_driver      = driver;
    g_initialized = true;

#if FOC_USE_LUT
    foc_lut_init();
#endif

    return 0;
}

/**
 * @brief  反初始化 FOC 模块
 * @return 平台驱动 deinit 的返回值；模块未初始化时返回 0
 */
int foc_deinit(void)
{
    int ret = 0;

    if (!g_initialized)
    {
        return 0;
    }

    if (g_driver != NULL && g_driver->deinit != NULL)
    {
        ret = g_driver->deinit();
    }

    g_driver      = NULL;
    g_initialized = false;
    return ret;
}

/**
 * @brief  使能或关闭三相桥臂输出
 * @param  enable true: 使能输出, false: 关闭输出
 * @return 0: 成功, -1: 模块未初始化或驱动未实现该接口, 其余为驱动返回值
 */
int foc_enable(bool enable)
{
    if (!g_initialized || g_driver == NULL || g_driver->enable == NULL)
    {
        return -1;
    }

    return g_driver->enable(enable);
}

/**
 * @brief  设置互补 PWM 死区时间
 * @param  deadtime_ns 死区时间（ns）
 * @return 0: 成功, -1: 模块未初始化或驱动未实现该接口, 其余为驱动返回值
 */
int foc_set_deadtime_ns(uint32_t deadtime_ns)
{
    if (!g_initialized || g_driver == NULL || g_driver->set_deadtime_ns == NULL)
    {
        return -1;
    }

    return g_driver->set_deadtime_ns(deadtime_ns);
}

/**
 * @brief  由机械角计算电角度
 * @param  shaft_angle 机械角度（rad）
 * @return 电角度（rad），等于机械角 × 极对数
 */
float foc_electrical_angle(float shaft_angle)
{
    float pole_pairs = g_initialized ? (float)g_config.pole_pairs
                                     : (float)FOC_DEFAULT_POLE_PAIRS;

    if (!foc_is_valid(shaft_angle))
    {
        return 0.0f;
    }

    return shaft_angle * pole_pairs;
}

/**
 * @brief  将任意角度归一化到 [0, 2π) 区间
 * @param  angle 输入角度（rad）
 * @return 归一化后的角度（rad）；输入非有限值时返回 0
 */
float foc_normalize_elect_angle(float angle)
{
    float normalized;

    if (!foc_is_valid(angle))
    {
        return 0.0f;
    }

    normalized = angle - floorf(angle * FOC_INV_TWO_PI) * FOC_TWO_PI;

    if (!foc_is_valid(normalized))
    {
        return 0.0f;
    }
    if (normalized < 0.0f)
    {
        normalized += FOC_TWO_PI;
    }
    if (normalized >= FOC_TWO_PI)
    {
        normalized = 0.0f;
    }

    return normalized;
}

/**
 * @brief  由编码器计数计算电角度
 * @param  counts         编码器累计计数
 * @param  counts_per_rev 编码器每机械圈计数
 * @param  offset_rad     电角度零位偏置（rad）
 * @param  direction      旋转方向，负值表示反向
 * @return 归一化到 [0, 2π) 的电角度（rad）；参数非法时返回 0
 */
float foc_angle_from_encoder(int32_t counts, float counts_per_rev,
                             float offset_rad, int8_t direction)
{
    float mechanical_angle;

    if (!foc_is_valid(counts_per_rev) || counts_per_rev <= 0.0f)
    {
        return 0.0f;
    }

    mechanical_angle = ((float)counts / counts_per_rev) * FOC_TWO_PI;
    if (direction < 0)
    {
        mechanical_angle = -mechanical_angle;
    }

    return foc_normalize_elect_angle(foc_electrical_angle(mechanical_angle) + offset_rad);
}

/**
 * @brief  Clarke 变换：三相静止坐标系 → 两相静止 αβ 坐标系（等幅值）
 * @param  a     A 相分量
 * @param  b     B 相分量
 * @param  c     C 相分量（三相对称时冗余）
 * @param  alpha 输出 α 轴分量
 * @param  beta  输出 β 轴分量
 */
void foc_clarke_transform(float a, float b, float c, float *alpha, float *beta)
{
    (void)c;

    if (alpha == NULL || beta == NULL)
    {
        return;
    }

    *alpha = a;
    *beta  = (a + 2.0f * b) * FOC_INV_SQRT3;
}

/**
 * @brief  逆 Clarke 变换：两相静止 αβ → 三相静止 abc（等幅值）
 * @param  alpha 输入 α 轴分量
 * @param  beta  输入 β 轴分量
 * @param  a     输出 A 相分量
 * @param  b     输出 B 相分量
 * @param  c     输出 C 相分量
 */
void foc_inv_clarke_transform(float alpha, float beta, float *a, float *b, float *c)
{
    if (a == NULL || b == NULL || c == NULL)
    {
        return;
    }

    *a = alpha;
    *b = -0.5f * alpha + FOC_SQRT3_2 * beta;
    *c = -0.5f * alpha - FOC_SQRT3_2 * beta;
}

/**
 * @brief  Park 变换：两相静止 αβ → 两相旋转 dq
 * @param  alpha 输入 α 轴分量
 * @param  beta  输入 β 轴分量
 * @param  theta 旋转角（电角度，rad）
 * @param  d     输出 d 轴分量
 * @param  q     输出 q 轴分量
 */
void foc_park_transform(float alpha, float beta, float theta, float *d, float *q)
{
    float sin_theta;
    float cos_theta;

    if (d == NULL || q == NULL)
    {
        return;
    }

    foc_sin_cos(theta, &sin_theta, &cos_theta);

    *d =  alpha * cos_theta + beta * sin_theta;
    *q = -alpha * sin_theta + beta * cos_theta;
}

/**
 * @brief  逆 Park 变换：两相旋转 dq → 两相静止 αβ
 * @param  d     输入 d 轴分量
 * @param  q     输入 q 轴分量
 * @param  theta 旋转角（电角度，rad）
 * @param  alpha 输出 α 轴分量
 * @param  beta  输出 β 轴分量
 */
void foc_inv_park_transform(float d, float q, float theta, float *alpha, float *beta)
{
    float sin_theta;
    float cos_theta;

    if (alpha == NULL || beta == NULL)
    {
        return;
    }

    foc_sin_cos(theta, &sin_theta, &cos_theta);

    *alpha = d * cos_theta - q * sin_theta;
    *beta  = d * sin_theta + q * cos_theta;
}

/**
 * @brief  计算当前调制方式下的线性区电压幅值上限
 * @param  vbus       母线电压（V）
 * @param  modulation 调制方式
 * @return SPWM: Vbus/2；SVPWM: Vbus/√3；vbus 非法时返回 0
 */
float foc_max_voltage(float vbus, foc_modulation_t modulation)
{
    if (!foc_is_valid(vbus) || vbus <= 0.0f)
    {
        return 0.0f;
    }

    if (modulation == FOC_MODULATION_SPWM)
    {
        return vbus * 0.5f;
    }

    return vbus * FOC_INV_SQRT3;
}

/**
 * @brief  按电压圆限幅，保持 dq 电压矢量方向不变
 * @param  ud          输入/输出 d 轴电压（V）
 * @param  uq          输入/输出 q 轴电压（V）
 * @param  max_voltage 电压矢量幅值上限（V）
 */
void foc_limit_voltage(float *ud, float *uq, float max_voltage)
{
    float magnitude;

    if (ud == NULL || uq == NULL)
    {
        return;
    }

    if (!foc_is_valid(*ud) || !foc_is_valid(*uq) ||
        !foc_is_valid(max_voltage) || max_voltage <= 0.0f)
    {
        *ud = 0.0f;
        *uq = 0.0f;
        return;
    }

    magnitude = sqrtf(*ud * *ud + *uq * *uq);

    if (magnitude > max_voltage && magnitude > FOC_EPSILON)
    {
        float scale = max_voltage / magnitude;

        *ud *= scale;
        *uq *= scale;
    }
}

/**
 * @brief  由 dq 轴电压计算三相占空比并下发到平台驱动
 * @param  Uq       q 轴电压（V）
 * @param  Ud       d 轴电压（V）
 * @param  angle_el 电角度（rad）
 */
void foc_set_phase_voltage(float Uq, float Ud, float angle_el)
{
    float sin_theta;
    float cos_theta;
    float alpha;
    float beta;
    float ua;
    float ub;
    float uc;
    float inv_vbus;
    float duty_a;
    float duty_b;
    float duty_c;

    if (!g_initialized || g_driver == NULL)
    {
        return;
    }
    if (!foc_is_valid(g_config.vbus) || g_config.vbus <= 0.0f)
    {
        return;
    }

    foc_limit_voltage(&Ud, &Uq, foc_max_voltage(g_config.vbus, g_config.modulation));

    foc_sin_cos(angle_el, &sin_theta, &cos_theta);

    alpha = Ud * cos_theta - Uq * sin_theta;
    beta  = Ud * sin_theta + Uq * cos_theta;

    ua = alpha;
    ub = -0.5f * alpha + FOC_SQRT3_2 * beta;
    uc = -0.5f * alpha - FOC_SQRT3_2 * beta;

    if (g_config.modulation == FOC_MODULATION_SVPWM)
    {
        float umax = (ua > ub) ? ua : ub;
        float umin = (ua < ub) ? ua : ub;
        float offset;

        if (uc > umax)
        {
            umax = uc;
        }
        if (uc < umin)
        {
            umin = uc;
        }

        offset = -0.5f * (umax + umin);
        ua += offset;
        ub += offset;
        uc += offset;
    }

    inv_vbus = 1.0f / g_config.vbus;

    duty_a = FOC_DUTY_CENTER + ua * inv_vbus;
    duty_b = FOC_DUTY_CENTER + ub * inv_vbus;
    duty_c = FOC_DUTY_CENTER + uc * inv_vbus;

    if (!foc_is_valid(duty_a))
    {
        duty_a = FOC_DUTY_CENTER;
    }
    if (!foc_is_valid(duty_b))
    {
        duty_b = FOC_DUTY_CENTER;
    }
    if (!foc_is_valid(duty_c))
    {
        duty_c = FOC_DUTY_CENTER;
    }

    foc_write_duty(foc_clamp(duty_a, 0.0f, 1.0f),
                   foc_clamp(duty_b, 0.0f, 1.0f),
                   foc_clamp(duty_c, 0.0f, 1.0f));
}

/**
 * @brief  获取当前极对数
 * @return 已初始化时返回运行配置，否则返回默认极对数
 */
uint8_t foc_get_pole_pairs(void)
{
    return g_initialized ? g_config.pole_pairs : (uint8_t)FOC_DEFAULT_POLE_PAIRS;
}

/**
 * @brief  获取当前母线电压
 * @return 已初始化时返回运行配置，否则返回默认母线电压
 */
float foc_get_vbus(void)
{
    return g_initialized ? g_config.vbus : FOC_DEFAULT_VBUS;
}

#ifdef FOC_SELFTEST
/**
 * @brief  FOC 数学自检（不访问硬件）
 * @return 0: 全部通过, -1: 存在失败项
 */
int foc_selftest(void)
{
    int   errors = 0;
    float alpha;
    float beta;
    float a;
    float b;
    float c;
    float d;
    float q;

    if (fabsf(foc_normalize_elect_angle(-FOC_PI) - FOC_PI) > 1.0e-4f)
    {
        errors++;
    }
    if (fabsf(foc_normalize_elect_angle(FOC_TWO_PI)) > 1.0e-5f)
    {
        errors++;
    }

    foc_clarke_transform(1.0f, -0.5f, -0.5f, &alpha, &beta);
    if (fabsf(alpha - 1.0f) > 1.0e-5f || fabsf(beta) > 1.0e-5f)
    {
        errors++;
    }

    foc_inv_clarke_transform(alpha, beta, &a, &b, &c);
    if (fabsf(a - 1.0f) > 1.0e-5f ||
        fabsf(b + 0.5f) > 1.0e-5f ||
        fabsf(c + 0.5f) > 1.0e-5f)
    {
        errors++;
    }

    foc_park_transform(1.0f, 0.0f, 0.0f, &d, &q);
    if (fabsf(d - 1.0f) > 1.0e-5f || fabsf(q) > 1.0e-5f)
    {
        errors++;
    }

    foc_inv_park_transform(1.0f, 0.0f, FOC_PI * 0.5f, &alpha, &beta);
    if (fabsf(alpha) > 1.0e-4f || fabsf(beta - 1.0f) > 1.0e-4f)
    {
        errors++;
    }

    if (fabsf(foc_max_voltage(24.0f, FOC_MODULATION_SVPWM) - 24.0f * FOC_INV_SQRT3) > 1.0e-4f)
    {
        errors++;
    }
    if (fabsf(foc_max_voltage(24.0f, FOC_MODULATION_SPWM) - 12.0f) > 1.0e-4f)
    {
        errors++;
    }

    return (errors == 0) ? 0 : -1;
}
#endif

/****************************************************************************/
/*							Static Functions    						    */
/****************************************************************************/

/**
 * @brief  判断浮点数是否为有限值
 * @param  value 输入值
 * @return true: 非 NaN 且非 Inf；false: 非法值
 */
static bool foc_is_valid(float value)
{
    return (isfinite(value) != 0);
}

/**
 * @brief  浮点钳位
 * @param  value 输入值
 * @param  lower 下限
 * @param  upper 上限
 * @return 钳位后的值
 * @note   不处理 NaN，调用方需先用 foc_is_valid() 拦截。
 */
static float foc_clamp(float value, float lower, float upper)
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

/**
 * @brief  计算 sin/cos，可选正弦查表 + 线性插值
 * @param  angle      输入角度（rad），内部会归一化
 * @param  sin_value  输出正弦值
 * @param  cos_value  输出余弦值
 */
static void foc_sin_cos(float angle, float *sin_value, float *cos_value)
{
    float theta = foc_normalize_elect_angle(angle);

    if (sin_value == NULL || cos_value == NULL)
    {
        return;
    }

#if FOC_USE_LUT
    uint32_t index;
    uint32_t next;
    float    position;
    float    fraction;
    float    cos_theta;

    if (!g_lut_ready)
    {
        foc_lut_init();
    }

    position = theta * ((float)FOC_LUT_SIZE * FOC_INV_TWO_PI);
    index    = (uint32_t)position;
    if (index >= (uint32_t)FOC_LUT_SIZE)
    {
        index    = (uint32_t)FOC_LUT_SIZE - 1U;
        position = (float)index;
    }
    fraction = position - (float)index;
    next     = (index + 1U) % (uint32_t)FOC_LUT_SIZE;
    *sin_value = g_sin_table[index] +
                 (g_sin_table[next] - g_sin_table[index]) * fraction;

    cos_theta = theta + FOC_PI * 0.5f;
    if (cos_theta >= FOC_TWO_PI)
    {
        cos_theta -= FOC_TWO_PI;
    }

    position = cos_theta * ((float)FOC_LUT_SIZE * FOC_INV_TWO_PI);
    index    = (uint32_t)position;
    if (index >= (uint32_t)FOC_LUT_SIZE)
    {
        index    = (uint32_t)FOC_LUT_SIZE - 1U;
        position = (float)index;
    }
    fraction = position - (float)index;
    next     = (index + 1U) % (uint32_t)FOC_LUT_SIZE;
    *cos_value = g_sin_table[index] +
                 (g_sin_table[next] - g_sin_table[index]) * fraction;
#else
    *sin_value = sinf(theta);
    *cos_value = cosf(theta);
#endif
}

/**
 * @brief  将三相占空比写入平台驱动
 * @param  duty_a A 相占空比
 * @param  duty_b B 相占空比
 * @param  duty_c C 相占空比
 * @note   优先使用 write_duty_abc 一次性更新，未实现时回退到逐通道写入。
 */
static void foc_write_duty(float duty_a, float duty_b, float duty_c)
{
    if (g_driver == NULL)
    {
        return;
    }

    if (g_driver->write_duty_abc != NULL)
    {
        g_driver->write_duty_abc(duty_a, duty_b, duty_c);
        return;
    }

    if (g_driver->write_duty != NULL)
    {
        g_driver->write_duty(0, duty_a);
        g_driver->write_duty(1, duty_b);
        g_driver->write_duty(2, duty_c);
    }
}

#if FOC_USE_LUT
/**
 * @brief  生成正弦查表
 * @note   在上电初始化时调用一次，占用 FOC_LUT_SIZE 个 float 的静态 RAM。
 */
static void foc_lut_init(void)
{
    uint32_t i;

    for (i = 0; i < (uint32_t)FOC_LUT_SIZE; i++)
    {
        g_sin_table[i] = sinf(FOC_TWO_PI * (float)i / (float)FOC_LUT_SIZE);
    }

    g_lut_ready = true;
}
#endif

/****************************************************************************/
/*								EOF											*/
/****************************************************************************/
