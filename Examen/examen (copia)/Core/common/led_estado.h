/* ============================================================================
 * led_estado.h - Control del LED de estado (LED2) mediante STM32 HAL
 * ============================================================================ */

#ifndef COMMON_LED_ESTADO_H_
#define COMMON_LED_ESTADO_H_

#include "stm32f4xx_hal.h"

/* Configura el pin PH1 como salida digital e inicia el temporizador */
void led_estado_init(void);

/* Alterna el estado del LED cada 250 ms sin bloquear el procesador */
void led_estado_loop(void);

#endif /* COMMON_LED_ESTADO_H_ */