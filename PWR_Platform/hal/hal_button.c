/*
*********************************************************************************************************
*                                                  HAL
*                                               Board Button Service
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
*                                               Board Button Service
* Filename      : hal_button.c
* Version       : V1.00.00
* Programmer(s) : PUREEAU
*********************************************************************************************************
* Note(s)       : L4 硬件抽象层 - 板级按键中断回调与非阻塞按压时长状态机实现
*
*********************************************************************************************************
*/
/*
*********************************************************************************************************
*                                              INCLUDE FILES
*********************************************************************************************************
*/
#define DEF_HAL_BUTTON_MODULE
#include "hal_button.h"
#include "lib_tick.h"
#include "main.h"
/*
*********************************************************************************************************
*                                              LOCAL DEFINES
*********************************************************************************************************
*/
/* 板级功能按键硬件引脚定义（按下为高电平，gpio.c 配置为下拉上升沿外部中断） */
#define HAL_BUTTON_PORT                 GPIOA
#define HAL_BUTTON_PIN                  GPIO_PIN_0
/*
*********************************************************************************************************
*                                            LOCAL DATA TYPES
*********************************************************************************************************
*/
/* 按键内部扫描状态机枚举（E = Enum 枚举，IDLE = 空闲等待） */
typedef enum hal_button_state_e {
    HAL_BUTTON_STATE_IDLE = 0,      /* 空闲等待中断触发或等待超时 */
    HAL_BUTTON_STATE_DEBOUNCE,      /* 按下消抖确认阶段           */
    HAL_BUTTON_STATE_PRESSED,       /* 已确认按下，累计按住时间   */
} HAL_BUTTON_STATE_E;
/*
*********************************************************************************************************
*                                         LOCAL GLOBAL VARIABLES
*********************************************************************************************************
*/
/* s_ = static（文件内私有变量），EXTI = External Interrupt（外部中断），ms = Millisecond（毫秒） */
static volatile uint8_t   s_button_exti_trigger_flag  = 0U;
static HAL_BUTTON_STATE_E s_button_state              = HAL_BUTTON_STATE_IDLE;
static uint32_t           s_button_timestamp_ms       = 0U;
static uint8_t            s_button_idle_timer_started = 0U;
/*
*********************************************************************************************************
*                                            GLOBAL FUNCTIONS
*********************************************************************************************************
*/
/**
 * @brief  GPIO 外部中断回调函数（覆写 STM32 HAL 弱定义，仅置位按键触发标志）
 * @param  GPIO_Pin  触发中断的引脚编号
 */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == HAL_BUTTON_PIN) {
        /* 仅置位触发标志，不在高优先级中断中做延时或轮询 */
        s_button_exti_trigger_flag = 1U;
    }
}
/**
 * @brief  初始化并复位板级按键扫描状态机
 */
void Hal_ButtonInit(void)
{
    s_button_exti_trigger_flag  = 0U;
    s_button_state              = HAL_BUTTON_STATE_IDLE;
    s_button_timestamp_ms       = 0U;
    s_button_idle_timer_started = 0U;
}
/**
 * @brief  非阻塞扫描按键时长与等待超时事件（需在主循环周期调用）
 * @retval HAL_BUTTON_EVENT_E 按键识别结果事件
 */
HAL_BUTTON_EVENT_E Hal_ButtonScan(void)
{
    switch (s_button_state) {
        case HAL_BUTTON_STATE_IDLE: {
            if (s_button_idle_timer_started == 0U) {
                s_button_timestamp_ms       = Lib_TickGetMs();
                s_button_idle_timer_started = 1U;
            }

            if (s_button_exti_trigger_flag == 1U) {
                s_button_exti_trigger_flag  = 0U;
                s_button_idle_timer_started = 0U;
                s_button_timestamp_ms       = Lib_TickGetMs();
                s_button_state              = HAL_BUTTON_STATE_DEBOUNCE;
            } else if (Lib_TickIsTimeout(s_button_timestamp_ms, DEF_HAL_BUTTON_WAIT_TIMEOUT_MS)) {
                s_button_idle_timer_started = 0U;
                return HAL_BUTTON_EVENT_IDLE_TIMEOUT;
            }
        }
            break;
        case HAL_BUTTON_STATE_DEBOUNCE: {
            if (Lib_TickIsTimeout(s_button_timestamp_ms, DEF_HAL_BUTTON_DEBOUNCE_MS)) {
                if (HAL_GPIO_ReadPin(HAL_BUTTON_PORT, HAL_BUTTON_PIN) == GPIO_PIN_SET) {
                    /* 消抖后仍为高电平，记录真实按下起始时刻 */
                    s_button_timestamp_ms = Lib_TickGetMs();
                    s_button_state        = HAL_BUTTON_STATE_PRESSED;
                } else {
                    s_button_state = HAL_BUTTON_STATE_IDLE;
                }
            }
        }
            break;
        case HAL_BUTTON_STATE_PRESSED: {
            if (Lib_TickIsTimeout(s_button_timestamp_ms, DEF_HAL_BUTTON_LONG_PRESS_MS)) {
                /* 持续按住 >= 6s：直接触发超长按事件并复位状态机 */
                s_button_state             = HAL_BUTTON_STATE_IDLE;
                s_button_exti_trigger_flag = 0U;
                return HAL_BUTTON_EVENT_LONG_PRESS;
            }

            if (HAL_GPIO_ReadPin(HAL_BUTTON_PORT, HAL_BUTTON_PIN) == GPIO_PIN_RESET) {
                /* 已松手，按按住时长区分中长按（3s~6s）与短按（< 3s） */
                s_button_state             = HAL_BUTTON_STATE_IDLE;
                s_button_exti_trigger_flag = 0U;
                if (Lib_TickIsTimeout(s_button_timestamp_ms, DEF_HAL_BUTTON_MEDIUM_PRESS_MS)) {
                    return HAL_BUTTON_EVENT_MEDIUM_PRESS;
                } else {
                    return HAL_BUTTON_EVENT_SHORT_PRESS;
                }
            }
        }
            break;
        default: {
            s_button_state              = HAL_BUTTON_STATE_IDLE;
            s_button_idle_timer_started = 0U;
        }
            break;
    }

    return HAL_BUTTON_EVENT_NONE;
}

/*
*********************************************************************************************************
*                                               MODULE END
*********************************************************************************************************
*/
