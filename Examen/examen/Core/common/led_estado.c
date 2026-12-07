/* ============================================================================
 * led_estado.c - Control del LED de estado (LED2) mediante STM32 HAL
 *
 * Que hace este codigo:
 *   Configura el pin PH1 como salida digital y hace parpadear el LED2 de forma
 *   periodica (cada 250 ms) para indicar que el sistema esta activo.
 *
 * Hardware y conexiones:
 *   - Elemento utilizado: LED2 (LED de estado en la board tactica).
 *   - Distribucion de pines:
 *       * PH1 -> LED2 (salida digital GPIO_PIN_1 en puerto GPIOH)
 * ============================================================================ */

#include "led_estado.h"

/* Intervalo de parpadeo en milisegundos */
#define LED2_PARPADEO_MS  250U

/* Marca de tiempo de la ultima conmutacion del LED */
static uint32_t ultimo_tick = 0U;

/* Funcion interna: prepara el hardware del puerto GPIOH y el pin PH1 */
static void led2_gpio_init(void)
{
    /* Estructura de configuracion con los parametros del pin (inicializada en ceros) */
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    /* 1. Encender la señal de reloj del puerto GPIOH antes de tocar sus registros */
    __HAL_RCC_GPIOH_CLK_ENABLE();

    /* 2. Dejar el LED apagado inicialmente */
    HAL_GPIO_WritePin(GPIOH, GPIO_PIN_1, GPIO_PIN_RESET);

    /* 3. Configurar PH1 como salida push-pull sin pull-up/pull-down */
    GPIO_InitStruct.Pin   = GPIO_PIN_1; // se elige el pin que se va a configurar (1)
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP; // se configura como salida push(3.3V)-pull(0V)
    GPIO_InitStruct.Pull  = GPIO_NOPULL; // se configura sin resistencias internas (sin pull-up/pull-down)
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;// configuramos la velocidad con la que baja y sube el voltaje cada vez que se cambia de estado 

    HAL_GPIO_Init(GPIOH, &GPIO_InitStruct); // este nos ayuda a guardar los cambios en el MCU para que se ejecuten 
}

/* Funcion publica de inicio: se llama una sola vez desde app_init() */
void led_estado_init(void)
{
    led2_gpio_init(); //Configura el hardware del pin PH1
    ultimo_tick = HAL_GetTick();//Toma la hora inicial del cronometro en ms
}

/* Funcion publica continua: se llama sin parar dentro de app_loop() */
void led_estado_loop(void)
{
    /* Consulta cuantos milisegundos han pasado desde que encendio la placa */
    uint32_t ahora = HAL_GetTick();

    /* Revisa si ya transcurrieron 250 ms desde el ultimo cambio de estado */
    if ((ahora - ultimo_tick) >= LED2_PARPADEO_MS)
    {
        ultimo_tick = ahora; //Reinicia el cronometro para los proximos 250 ms
        HAL_GPIO_TogglePin(GPIOH, GPIO_PIN_1); //Invierte el pin: si estaba en 0V pasa a 3.3V y viceversa
    }
}