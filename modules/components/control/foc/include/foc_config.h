
#ifndef __FOC_CONFIG_H_
#define __FOC_CONFIG_H_
/****************************************************************************/
/*								Includes									*/
/****************************************************************************/

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/*								Macros										*/
/****************************************************************************/
/* 默认电机极对数，电角度 = 机械角 × 极对数 */
#ifndef FOC_DEFAULT_POLE_PAIRS
#define FOC_DEFAULT_POLE_PAIRS      (7)
#endif
/* 默认母线电压（V），用于电压限幅与占空比折算 */
#ifndef FOC_DEFAULT_VBUS
#define FOC_DEFAULT_VBUS            (24.0f)
#endif
/* 1: 使用正弦查表插值；0: 直接调用 sinf/cosf */
#ifndef FOC_USE_LUT
#define FOC_USE_LUT                 (0)
#endif
/* 正弦查表点数，点数越多精度越高、占用的静态 RAM 越大 */
#ifndef FOC_LUT_SIZE
#define FOC_LUT_SIZE                (1024)
#endif

/****************************************************************************/
/*								Typedefs									*/
/****************************************************************************/

/**
 * @brief FOC 调制方式
 */
typedef enum
{
    FOC_MODULATION_SPWM  = 0,   /**< 双极性 SPWM，线性区相电压峰值 Vbus/2 */
    FOC_MODULATION_SVPWM,       /**< SVPWM（零序注入），线性区相电压峰值 Vbus/√3 */
} foc_modulation_t;

/* 默认调制方式，可在编译选项中覆盖 */
#ifndef FOC_DEFAULT_MODULATION
#define FOC_DEFAULT_MODULATION      FOC_MODULATION_SVPWM
#endif

#ifdef __cplusplus
}
#endif
#endif
/****************************************************************************/
/*								EOF											*/
/****************************************************************************/
