/* ============================================================================
 * led_estado.c - LED de estado (blinky a 250 ms) controlado por el TIM4
 *
 * Para que sirve este codigo (punto 1 del examen):
 *   El examen pide que el LED de estado parpadee cada 250 ms "controlado de
 *   forma independiente por un TimerX". Por eso NO usamos HAL_GetTick() en el
 *   while(1): usamos el temporizador TIM4, que genera una interrupcion cada
 *   250 ms y dentro de esa interrupcion se invierte el LED. Asi el LED sigue
 *   parpadeando aunque el programa principal este ocupado (por ejemplo,
 *   imprimiendo los 512 datos del ADC por la UART).
 *
 * Hardware y conexiones:
 *   - PH1 -> LED de estado (salida digital push-pull).
 *
 * Calculo del tiempo (reloj del TIM4):
 *   - El TIM4 esta en el bus APB1 = 50 MHz. Como el divisor de APB1 es 2,
 *     el hardware duplica el reloj de los timers: TIM4 recibe 100 MHz.
 *   - Prescaler = 9999  -> 100 MHz / (9999 + 1) = 10 kHz (un conteo cada 0,1 ms)
 *   - Periodo   = 2499  -> (2499 + 1) conteos * 0,1 ms = 250 ms
 * ============================================================================ */

#include "led_estado.h"

/* Valores del TIM4 calculados arriba para obtener exactamente 250 ms */
#define LED_ESTADO_TIM_PRESCALER  9999U   /* 100 MHz / 10000 = 10 kHz */
#define LED_ESTADO_TIM_PERIODO    2499U   /* 2500 conteos de 0,1 ms = 250 ms */

/* Manejador global del TIM4: stm32f4xx_it.c lo necesita para atender la interrupcion */
TIM_HandleTypeDef htim4_led = {0};

/* Funcion interna: prepara el puerto GPIOH y el pin PH1 como salida */
static void led_estado_gpio_init(void)
{
    /* Estructura de configuracion con los parametros del pin (inicializada en ceros) */
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    /* 1. Encender la senal de reloj del puerto GPIOH antes de tocar sus registros */
    __HAL_RCC_GPIOH_CLK_ENABLE();

    /* 2. Dejar el LED apagado inicialmente */
    HAL_GPIO_WritePin(LED_ESTADO_PUERTO, LED_ESTADO_PIN, GPIO_PIN_RESET);

    /* 3. Configurar PH1 como salida push-pull sin resistencias internas */
    GPIO_InitStruct.Pin   = LED_ESTADO_PIN;        /* Pin que se va a configurar (PH1) */
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;   /* Salida push (3.3 V) - pull (0 V) */
    GPIO_InitStruct.Pull  = GPIO_NOPULL;           /* Sin pull-up ni pull-down */
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;   /* Velocidad baja: un LED no necesita mas */
    HAL_GPIO_Init(LED_ESTADO_PUERTO, &GPIO_InitStruct); /* Escribe la configuracion en los registros */
}

/* Funcion interna: configura el TIM4 para que genere una interrupcion cada 250 ms */
static void led_estado_timer_init(void)
{
    /* 1. Encender el reloj del periferico TIM4 */
    __HAL_RCC_TIM4_CLK_ENABLE();

    /* 2. Parametros de la base de tiempo */
    htim4_led.Instance               = TIM4;                           /* Usamos el temporizador TIM4 */
    htim4_led.Init.Prescaler         = LED_ESTADO_TIM_PRESCALER;       /* Divide 100 MHz hasta 10 kHz */
    htim4_led.Init.CounterMode       = TIM_COUNTERMODE_UP;             /* Cuenta de 0 hacia arriba */
    htim4_led.Init.Period            = LED_ESTADO_TIM_PERIODO;         /* Llega a 2499 y se reinicia (250 ms) */
    htim4_led.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;         /* Sin division extra */
    htim4_led.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;  /* ARR con buffer (sin glitches) */

    /* 3. Escribir la configuracion en los registros del TIM4 (PSC, ARR, CR1) */
    if (HAL_TIM_Base_Init(&htim4_led) != HAL_OK)
    {
        while (1) { }   /* Si falla, nos quedamos aqui para verlo con el depurador */
    }

    /* 4. Habilitar la interrupcion del TIM4 en el NVIC (prioridad baja: 6) */
    HAL_NVIC_SetPriority(TIM4_IRQn, 6U, 0U);
    HAL_NVIC_EnableIRQ(TIM4_IRQn);

    /* 5. Arrancar el contador con la interrupcion de "update" (desborde) activada */
    HAL_TIM_Base_Start_IT(&htim4_led);
}

/* Funcion publica de inicio: se llama una sola vez desde app_init() */
void led_estado_init(void)
{
    led_estado_gpio_init();   /* Configura el pin PH1 */
    led_estado_timer_init();  /* Configura y arranca el TIM4 */
}

/* Callback de HAL: se ejecuta cada vez que CUALQUIER timer se desborda con
 * interrupcion. Por eso preguntamos cual timer fue antes de hacer algo.
 * (El TIM3 del LED RGB tambien llega aqui cuando termina su rafaga DMA). */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM4)                              /* Fue el TIM4 (pasaron 250 ms)? */
    {
        HAL_GPIO_TogglePin(LED_ESTADO_PUERTO, LED_ESTADO_PIN); /* Invierte el LED: 0 V <-> 3.3 V */
    }
}
