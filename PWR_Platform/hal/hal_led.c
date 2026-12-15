/*
*********************************************************************************************************
*                                                  HAL
*                                               Board LED Service
*                  ****************************************************************
*                  ****************************************************************
*
* LICENSING TERMS:
* ---------------
*               TBD
*               You can contact us at PUREEAU@qq.com.
*
*********************************************************************************************************
*/
/*
*********************************************************************************************************
*                                               Board LED Service
* Filename      : hal_led.c
* Version       : V1.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : L4 硬件抽象层 - 板级 LED 引脚控制与非阻塞节拍查表灯效实现
*
*********************************************************************************************************
*/
/*
*********************************************************************************************************
*                                              INCLUDE FILES
*********************************************************************************************************
*/
#define DEF_HAL_LED_MODULE
#include "hal_led.h"
#include "lib_tick.h"
#include "main.h"
#include <stddef.h>

/*
*********************************************************************************************************
*                                              LOCAL DEFINES
*********************************************************************************************************
*/
/* 板级系统指示灯硬件引脚定义（LED = Light Emitting Diode 发光二极管，SYS = System 系统） */
#define HAL_LED_SYS_PORT                GPIOB
#define HAL_LED_SYS_PIN                 GPIO_PIN_1

/* 计算静态数组元素个数宏（ARR = Array 数组，CNT = Count 元素数量） */
#define HAL_LED_ARR_CNT(arr)            ((uint8_t)(sizeof(arr) / sizeof((arr)[0])))
/*
*********************************************************************************************************
*                                            LOCAL DATA TYPES
*********************************************************************************************************
*/
/* 单步灯效节拍结构体（T = Type 类型，MS = Millisecond 毫秒） */
typedef struct hal_led_step_t {
    HAL_LED_STATE_E State;
    uint16_t        DurationMs;
} HAL_LED_STEP_T;

/* 灯效模式查表描述结构体（CNT = Count 节拍步数） */
typedef struct hal_led_pattern_t {
    const HAL_LED_STEP_T *Steps;
    uint8_t               StepCnt;
} HAL_LED_PATTERN_T;

/* 单个 LED 非阻塞运行控制块（CTRL = Control 控制，IDX = Index 索引） */
typedef struct hal_led_ctrl_t {
    HAL_LED_MODE_E Mode;
    uint8_t        StepIdx;
    uint32_t       StepStartMs;
} HAL_LED_CTRL_T;
/*
*********************************************************************************************************
*                                             LOCAL CONSTANTS
*********************************************************************************************************
*/
/* 正常 App 程序运行态：500ms 亮 / 500ms 灭均匀闪烁 */
static const HAL_LED_STEP_T s_led_steps_app[] = {
    { HAL_LED_ON,   500U },
    { HAL_LED_OFF,  500U },
};

/* Bootloader 程序运行态：单闪（亮 150ms + 灭 1350ms，总周期 1.5s） */
static const HAL_LED_STEP_T s_led_steps_bootloader[] = {
    { HAL_LED_ON,   150U },
    { HAL_LED_OFF, 1350U },
};

/* 备份 App 程序运行态：双闪（亮 200ms -> 灭 200ms -> 亮 200ms -> 灭 1000ms，总周期 1.6s） */
static const HAL_LED_STEP_T s_led_steps_backup_app[] = {
    { HAL_LED_ON,   200U },
    { HAL_LED_OFF,  200U },
    { HAL_LED_ON,   200U },
    { HAL_LED_OFF, 1000U },
};
/* 按 HAL_LED_MODE_E 索引的灯效节拍表（常亮/常灭为静态模式，Steps 为 NULL） */
static const HAL_LED_PATTERN_T s_led_pattern_table[HAL_LED_MODE_MAX] = {
    [HAL_LED_MODE_OFF]              = { NULL,                    0U                                    },
    [HAL_LED_MODE_ON]               = { NULL,                    0U                                    },
    [HAL_LED_MODE_BLINK_APP]        = { s_led_steps_app,         HAL_LED_ARR_CNT(s_led_steps_app)        },
    [HAL_LED_MODE_BLINK_BOOTLOADER] = { s_led_steps_bootloader,  HAL_LED_ARR_CNT(s_led_steps_bootloader) },
    [HAL_LED_MODE_BLINK_BACKUP_APP] = { s_led_steps_backup_app,  HAL_LED_ARR_CNT(s_led_steps_backup_app) },
};

/*
*********************************************************************************************************
*                                         LOCAL GLOBAL VARIABLES
*********************************************************************************************************
*/
/* s_ = static（文件内私有变量），ms = Millisecond（毫秒） */
static uint32_t       s_led_last_toggle_ms[HAL_LED_ID_MAX] = {0U};
static HAL_LED_CTRL_T s_led_ctrl[HAL_LED_ID_MAX]           = {0};
/*
*********************************************************************************************************
*                                            GLOBAL FUNCTIONS
*********************************************************************************************************
*/
/**
 * @brief  初始化板级 LED 服务状态并默认熄灭所有指示灯
 */
void Hal_LedInit(void)
{
    uint32_t idx;
    uint32_t now_ms = Lib_TickGetMs();

    for (idx = 0UL; idx < (uint32_t)HAL_LED_ID_MAX; idx++) {
        s_led_last_toggle_ms[idx]   = now_ms;
        s_led_ctrl[idx].Mode        = HAL_LED_MODE_OFF;
        s_led_ctrl[idx].StepIdx     = 0U;
        s_led_ctrl[idx].StepStartMs = now_ms;
        Hal_LedSet((HAL_LED_ID_E)idx, HAL_LED_OFF);
    }
}
/**
 * @brief  设置指定板级 LED 的亮灭状态（低电平点亮，与 gpio.c 初始化默认电平一致）
 * @param  led_id  LED 编号
 * @param  state   目标开关状态（HAL_LED_OFF / HAL_LED_ON）
 */
void Hal_LedSet(HAL_LED_ID_E led_id, HAL_LED_STATE_E state)
{
    if (led_id >= HAL_LED_ID_MAX) {
        return;
    }

    if (led_id == HAL_LED_ID_SYS) {
        HAL_GPIO_WritePin(HAL_LED_SYS_PORT,
                          HAL_LED_SYS_PIN,
                          (state == HAL_LED_ON) ? GPIO_PIN_RESET : GPIO_PIN_SET);
    }
}
/**
 * @brief  翻转指定板级 LED 电平状态
 * @param  led_id  LED 编号
 */
void Hal_LedToggle(HAL_LED_ID_E led_id)
{
    if (led_id >= HAL_LED_ID_MAX) {
        return;
    }

    if (led_id == HAL_LED_ID_SYS) {
        HAL_GPIO_TogglePin(HAL_LED_SYS_PORT, HAL_LED_SYS_PIN);
    }
}

/**
 * @brief  非阻塞周期翻转指定板级 LED（需在主循环中周期调用）
 * @param  led_id     LED 编号
 * @param  period_ms  Millisecond（翻转周期，单位：毫秒）
 */
void Hal_LedBlinkWork(HAL_LED_ID_E led_id, uint32_t period_ms)
{
    if ((led_id >= HAL_LED_ID_MAX) || (period_ms == 0UL)) {
        return;
    }

    if (Lib_TickIsTimeout(s_led_last_toggle_ms[led_id], period_ms)) {
        s_led_last_toggle_ms[led_id] = Lib_TickGetMs();
        Hal_LedToggle(led_id);
    }
}

/**
 * @brief  切换指定板级 LED 的非阻塞灯效工作模式（同模式重复设置不重置节拍）
 * @param  led_id  LED 编号
 * @param  mode    目标灯效模式（HAL_LED_MODE_E）
 */
void Hal_LedSetMode(HAL_LED_ID_E led_id, HAL_LED_MODE_E mode)
{
    const HAL_LED_PATTERN_T *pattern;

    if ((led_id >= HAL_LED_ID_MAX) || (mode >= HAL_LED_MODE_MAX)) {
        return;
    }

    if (s_led_ctrl[led_id].Mode == mode) {
        return;
    }

    s_led_ctrl[led_id].Mode        = mode;
    s_led_ctrl[led_id].StepIdx     = 0U;
    s_led_ctrl[led_id].StepStartMs = Lib_TickGetMs();

    pattern = &s_led_pattern_table[mode];
    if ((pattern->Steps != NULL) && (pattern->StepCnt > 0U)) {
        Hal_LedSet(led_id, pattern->Steps[0].State);
    } else {
        Hal_LedSet(led_id, (mode == HAL_LED_MODE_ON) ? HAL_LED_ON : HAL_LED_OFF);
    }
}
/**
 * @brief  非阻塞推进所有板级 LED 的灯效节拍（需在主循环中周期调用）
 */
void Hal_LedWork(void)
{
    uint32_t idx;

    for (idx = 0UL; idx < (uint32_t)HAL_LED_ID_MAX; idx++) {
        HAL_LED_CTRL_T          *ctrl    = &s_led_ctrl[idx];
        const HAL_LED_PATTERN_T *pattern = &s_led_pattern_table[ctrl->Mode];
        const HAL_LED_STEP_T    *step;

        if ((pattern->Steps == NULL) || (pattern->StepCnt == 0U)) {
            continue;
        }

        step = &pattern->Steps[ctrl->StepIdx];
        if (Lib_TickIsTimeout(ctrl->StepStartMs, (uint32_t)step->DurationMs)) {
            ctrl->StepIdx     = (uint8_t)((ctrl->StepIdx + 1U) % pattern->StepCnt);
            ctrl->StepStartMs = Lib_TickGetMs();
            Hal_LedSet((HAL_LED_ID_E)idx, pattern->Steps[ctrl->StepIdx].State);
        }
    }
}

/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
