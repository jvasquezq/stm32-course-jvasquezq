/* ============================================================================
 * joystick_adc.h - Joystick: VRX (PA0), VRY (PA1) por ADC1 y SW por EXTI
 * ============================================================================ */

#ifndef JOYSTICK_ADC_H
#define JOYSTICK_ADC_H

#include <stdint.h>
#include "stm32f4xx_hal.h"

/* Tamano de la captura: 512 muestras por canal, 2 canales (X y Y) */
#define JOY_NUM_MUESTRAS     512U
#define JOY_NUM_CANALES      2U

/* Limites de la frecuencia de muestreo (comando adcFrecuencia) */
#define JOY_FS_DEFECTO_HZ    20000UL   /* 20 kHz: mas de 6 muestras por ciclo de una senal de 3 kHz */
#define JOY_FS_MIN_HZ        100UL
#define JOY_FS_MAX_HZ        100000UL

/* El joystick esta montado girado 90 grados: el canal VRX (PA0) cambia al mover
 * la palanca ARRIBA/ABAJO y el canal VRY (PA1) al moverla a los LADOS.
 * 1: X = PA1 (horizontal) y Y = PA0 (vertical); 0: X = PA0 y Y = PA1.
 * Afecta a la OLED y a los comandos 'joystick' y 'adcImprimir' por igual. */
#define JOY_INTERCAMBIAR_EJES  1

/* Pin del boton SW del joystick: PB0 -> linea EXTI0.
 * (PB8 NO se puede usar: es el SCL de la OLED). Si cambias el pin, cambia tambien la linea EXTI: pines 10 a 15 -> EXTI15_10_IRQn,
 * pines 5 a 9 -> EXTI9_5_IRQn, pin 0 -> EXTI0_IRQn, etc. (y su handler en stm32f4xx_it.c) */
#define JOY_SW_PUERTO        GPIOB
#define JOY_SW_PIN           GPIO_PIN_0
#define JOY_SW_IRQn          EXTI0_IRQn
#define JOY_SW_CLK_ENABLE()  __HAL_RCC_GPIOB_CLK_ENABLE()

/* Manejadores usados por stm32f4xx_it.c */
extern ADC_HandleTypeDef hadc1;
extern DMA_HandleTypeDef hdma_adc1;

/* Arreglos de 512 datos (uno por senal) que pide el examen */
extern uint16_t joy_x_datos[JOY_NUM_MUESTRAS];
extern uint16_t joy_y_datos[JOY_NUM_MUESTRAS];

void     joystick_init(void);                           /* Configura ADC, TIM2, DMA y SW, y arranca */
uint8_t  joystick_set_frecuencia(uint32_t frecuencia_hz);/* Cambia fs (1 = ok, 0 = fuera de rango) */
uint32_t joystick_get_frecuencia(void);                 /* Lee fs actual en Hz */
void     joystick_pedir_captura(void);                  /* Inicia una captura de 512 muestras */
uint8_t  joystick_captura_lista(void);                  /* 1 = captura terminada */
uint16_t joystick_get_x(void);                          /* Ultimo valor de VRX (0-4095) */
uint16_t joystick_get_y(void);                          /* Ultimo valor de VRY (0-4095) */
uint8_t  joystick_sw_leer(void);                        /* 1 = se presiono el SW (una vez por pulsacion) */

#endif /* JOYSTICK_ADC_H */
