/* ============================================================================
 * heartbeat.c - Control del parpadeo del LED de estado (LD2) con temporizador
 *
 * Que hace este codigo:
 * Hace parpadear el LED verde integrado en la placa (LD2, en el pin PA5)
 * usando un reloj interno (TIM4). Como funciona por interrupciones en
 * segundo plano, el LED sigue parpadeando solo sin frenar el programa
 * principal y permite cambiar su velocidad desde la consola con 'blink'.
 * ============================================================================ */

/* Libreria HAL de STM32 y cabeceras propias del modulo y del sistema */
#include "stm32f4xx_hal.h"
#include "heartbeat.h"
#include "system.h"

/* Constantes de hardware para el parpadeo */
#define HB_TIM       TIM4        /* Temporizador interno elegido para el LED */
#define HB_TICK_HZ   10000U      /* Velocidad de conteo del reloj: 10,000 pasos por segundo */
#define HB_LED_PORT  GPIOA       /* Puerto donde esta conectado el LED LD2 */
#define HB_LED_PIN   GPIO_PIN_5  /* Pin exacto del LED LD2 (PA5) */

/* Variables privadas guardadas solo dentro de este archivo */
static TIM_HandleTypeDef htim_hb;       /* Controlador del temporizador TIM4 */
static volatile uint32_t hb_period_ms;  /* Guarda cada cuantos milisegundos cambia el LED */

/* Averigua a que velocidad real funciona el reloj interno que alimenta a TIM4 */
static uint32_t hb_timer_clock_hz(void)
{
    uint32_t pclk1 = HAL_RCC_GetPCLK1Freq();
    if ((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1) {
        return pclk1;
    }
    return 2U * pclk1;
}

/* Enciende el pin del LED, configura el temporizador TIM4 y arranca el parpadeo */
void heartbeat_init(uint32_t toggle_ms)
{
    GPIO_InitTypeDef gpio = {0};

    /* 1. Enciende la energia (reloj) del puerto A y del temporizador TIM4 */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_TIM4_CLK_ENABLE();

    /* 2. Configura el pin PA5 como salida digital para prender y apagar el LED */
    gpio.Pin   = HB_LED_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(HB_LED_PORT, &gpio);

    /* 3. Configura el temporizador para que cuente hasta cumplir 'toggle_ms' milisegundos */
    hb_period_ms = toggle_ms;
    htim_hb.Instance               = HB_TIM;
    htim_hb.Init.Prescaler         = (hb_timer_clock_hz() / HB_TICK_HZ) - 1U; /* Divide el reloj a 10 kHz */
    htim_hb.Init.CounterMode       = TIM_COUNTERMODE_UP;                      /* Cuenta hacia arriba */
    htim_hb.Init.Period            = (toggle_ms * (HB_TICK_HZ / 1000U)) - 1U; /* Meta de conteo */
    htim_hb.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim_hb.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_Base_Init(&htim_hb) != HAL_OK) {
        Error_Handler();
    }

    /* 4. Activa la interrupcion de TIM4 (prioridad 3, menor que UART) y arranca el reloj */
    HAL_NVIC_SetPriority(TIM4_IRQn, 3, 0);
    HAL_NVIC_EnableIRQ(TIM4_IRQn);
    if (HAL_TIM_Base_Start_IT(&htim_hb) != HAL_OK) {
        Error_Handler();
    }
}

/* Cambia la velocidad del parpadeo en vivo; devuelve false si el numero esta fuera de rango */
bool heartbeat_set_period(uint32_t toggle_ms)
{
    if ((toggle_ms < HEARTBEAT_MIN_MS) || (toggle_ms > HEARTBEAT_MAX_MS)) {
        return false;
    }
    hb_period_ms = toggle_ms;
    /* Actualiza la meta de conteo del temporizador al instante */
    __HAL_TIM_SET_AUTORELOAD(&htim_hb, (toggle_ms * (HB_TICK_HZ / 1000U)) - 1U);
    return true;
}

/* Devuelve cada cuantos milisegundos esta parpadeando el LED actualmente */
uint32_t heartbeat_get_period(void)
{
    return hb_period_ms;
}

/* ---- Lado de las interrupciones ---- */

/* Atiende el aviso del temporizador TIM4 y se lo pasa a la libreria HAL */
void TIM4_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim_hb);
}

/* Se dispara sola cada vez que TIM4 llega a la meta: invierte el estado del LED (prendido/apagado) */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == HB_TIM) {
        HAL_GPIO_TogglePin(HB_LED_PORT, HB_LED_PIN);
    }
}