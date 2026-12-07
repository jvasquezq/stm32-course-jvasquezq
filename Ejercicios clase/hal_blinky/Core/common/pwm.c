/* ============================================================================
 * pwm.c - Control de brillo / potencia por PWM en el pin PA6 (Arduino D12)
 *
 * Que hace este codigo:
 * Genera una senal PWM (encendido y apagado muy rapido, 1000 veces por
 * segundo) usando el temporizador TIM3. Al cambiar el porcentaje de tiempo
 * que la senal pasa encendida (de 0 % a 100 %), permite regular el brillo de
 * un LED o la velocidad de un motor conectado al pin PA6 sin gastar CPU.
 * ============================================================================ */

/* Libreria HAL de STM32 y cabeceras propias del modulo y del sistema */
#include "stm32f4xx_hal.h"
#include "pwm.h"
#include "system.h"

/* Constantes de tiempo para lograr una frecuencia exacta de 1 kHz */
#define PWM_TICK_HZ         1000000U  /* Velocidad del reloj del timer: 1 MHz (1 microsegundo por paso) */
#define PWM_PERIOD_TICKS    1000U     /* Total de pasos por ciclo: 1000 us = 1 ms (1000 Hz = 1 kHz) */

/* Variables privadas guardadas solo dentro de este archivo */
static TIM_HandleTypeDef htim_pwm;    /* Controlador del temporizador TIM3 */
static bool pwm_started = false;      /* Seguro que indica si el PWM ya fue encendido */
static uint32_t pwm_duty = 0U;        /* Guarda el porcentaje actual (0 a 100) */

/* Declaracion previa de la funcion interna que calcula el reloj del timer */
static uint32_t pwm_timer_clock_hz(void);

/* Prepara el pin PA6, configura el temporizador TIM3 a 1 kHz y arranca la senal en 0 % */
void pwm_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    TIM_OC_InitTypeDef channel = {0};

    /* 1. Enciende la energia (reloj) del puerto A y del temporizador TIM3 */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_TIM3_CLK_ENABLE();

    /* 2. Conecta el pin PA6 (D12 en la placa) a la salida del temporizador TIM3 */
    gpio.Pin       = GPIO_PIN_6;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_NOPULL;
    gpio.Speed     = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF2_TIM3;
    HAL_GPIO_Init(GPIOA, &gpio);

    /* 3. Configura el reloj base para que cuente de 0 a 999 cada milisegundo (1 kHz) */
    htim_pwm.Instance               = TIM3;
    htim_pwm.Init.Prescaler         = (pwm_timer_clock_hz() / PWM_TICK_HZ) - 1U;
    htim_pwm.Init.CounterMode       = TIM_COUNTERMODE_UP;
    htim_pwm.Init.Period            = PWM_PERIOD_TICKS - 1U;
    htim_pwm.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim_pwm.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_PWM_Init(&htim_pwm) != HAL_OK) {
        Error_Handler();
    }

    /* 4. Configura el Canal 1: mantiene el pin encendido hasta alcanzar el valor 'Pulse' */
    channel.OCMode     = TIM_OCMODE_PWM1;
    channel.Pulse      = 0U;                    /* Arranca apagado (0 %) */
    channel.OCPolarity = TIM_OCPOLARITY_HIGH;
    channel.OCFastMode = TIM_OCFAST_DISABLE;
    if (HAL_TIM_PWM_ConfigChannel(&htim_pwm, &channel, TIM_CHANNEL_1) != HAL_OK) {
        Error_Handler();
    }

    /* 5. Arranca la generacion de la senal (el hardware lo hace solo, sin interrupciones) */
    if (HAL_TIM_PWM_Start(&htim_pwm, TIM_CHANNEL_1) != HAL_OK) {
        Error_Handler();
    }
    pwm_started = true; /* Marca que el PWM ya esta activo y listo para usarse */
}

/* Ajusta el porcentaje de encendido (0 a 100 %); devuelve false si no es valido o no inicio */
bool pwm_set_duty(uint32_t percent)
{
    if ((!pwm_started) || (percent > 100U)) {
        return false;
    }
    pwm_duty = percent;
    /* Calcula cuantos microsegundos (de 0 a 1000) debe pasar encendida la senal */
    __HAL_TIM_SET_COMPARE(&htim_pwm, TIM_CHANNEL_1, percent * (PWM_PERIOD_TICKS / 100U));
    return true;
}

/* Devuelve el ultimo porcentaje configurado (0 a 100) */
uint32_t pwm_get_duty(void)
{
    return pwm_duty;
}

/* Averigua a que velocidad real funciona el reloj interno que alimenta a TIM3 */
static uint32_t pwm_timer_clock_hz(void)
{
    uint32_t pclk1 = HAL_RCC_GetPCLK1Freq();

    if ((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1) {
        return pclk1;
    }
    return 2U * pclk1;
}