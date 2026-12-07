/* ============================================================================
 * led_estado.h - LED de estado (PH1) con parpadeo de 250 ms hecho por el TIM4
 * ============================================================================ */

#ifndef COMMON_LED_ESTADO_H_
#define COMMON_LED_ESTADO_H_

#include "stm32f4xx_hal.h"

/* Pin fisico del LED de estado */
#define LED_ESTADO_PUERTO   GPIOH
#define LED_ESTADO_PIN      GPIO_PIN_1

/* Manejador del TIM4 (se usa en TIM4_IRQHandler dentro de stm32f4xx_it.c) */
extern TIM_HandleTypeDef htim4_led;

/* Configura PH1 como salida y arranca el TIM4 con interrupcion cada 250 ms */
void led_estado_init(void);

#endif /* COMMON_LED_ESTADO_H_ */
