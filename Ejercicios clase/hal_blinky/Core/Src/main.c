/* ============================================================================
 * main.c - Punto de entrada y director de orquesta del programa
 * Autor: Juliana Andrea Vasquez Quintero
 *
 * Que hace este codigo:
 * Es lo primero que ejecuta el microcontrolador al recibir energia.
 * Enciende en orden los componentes basicos (libreria HAL, reloj principal,
 * parpadeo del LED LD2 y la aplicacion de la etapa elegida) y luego entra
 * en un ciclo infinito donde la placa trabaja sin detenerse.
 * ============================================================================ */

/* Libreria base HAL de STM32 y cabeceras de los modulos principales */
#include "stm32f4xx_hal.h"
#include "app.h"
#include "system.h"
#include "heartbeat.h"

/* Funcion principal donde arranca todo el programa */
int main(void)
{
    /* 1. Prepara la libreria HAL y el contador de milisegundos (HAL_GetTick) */
    HAL_Init();

    /* 2. Enciende el reloj interno de 16 MHz que da ritmo a toda la placa */
    SystemClock_Config();

    /* 3. Arranca el parpadeo automatico del LED LD2 cada 250 ms (2 veces por segundo) */
    heartbeat_init(250U);

    /* 4. Prepara la aplicacion especifica de la etapa cargada (UART, DMA, PWM, etc.) */
    app_init();

    /* 5. Bucle infinito: repite el trabajo de la aplicacion mientras la placa este encendida */
    while (1)
    {
        app_loop();
    }
}