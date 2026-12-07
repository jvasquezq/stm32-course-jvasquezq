/* ============================================================================
 * main.c - Punto de entrada y director de orquesta del programa
 * Autor: Juliana Andrea Vasquez Quintero
 *
 * Que hace este codigo:
 * Es lo primero que ejecuta el microcontrolador al recibir energia.
 * Inicializa la libreria HAL, delega el arranque de la etapa elegida a
 * app_init() y entra en un bucle infinito ejecutando app_loop().
 * ============================================================================ */

/* Libreria base HAL de STM32F4 y contrato comun de la aplicacion */
#include "stm32f4xx_hal.h"
#include "app.h"

/* Funcion principal donde arranca todo el programa */
int main(void)
{
    /* 1. Prepara la libreria HAL y el contador de milisegundos (HAL_GetTick) */
    HAL_Init();

    /* 2. Inicializa la etapa activa (reloj, pines/LED LD2, UART, DMA, PWM, etc.) */
    app_init();

    /* 3. Bucle infinito: ejecuta el trabajo continuo de la etapa activa */
    while (1)
    {
        app_loop();
    }
}