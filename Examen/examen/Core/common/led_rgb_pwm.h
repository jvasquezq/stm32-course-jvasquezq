/* ============================================================================
 * led_rgb_pwm.h - LED RGB con PWM en TIM3 (PA6=R, PA7=G, PB1=B) y DMA
 * ============================================================================ */

#ifndef LED_RGB_H                   /* Evita que el archivo se incluya dos veces */
#define LED_RGB_H

#include <stdint.h>                 /* Tipos enteros estandar como uint8_t */
#include "stm32f4xx_hal.h"          /* Tipo DMA_HandleTypeDef */

#define LED_RGB_PWM_PERIOD        999U  /* 1000 pasos de ciclo util (0 a 999) -> PWM de 1 kHz */
#define LED_RGB_PWM_PRESCALER     199U   /* 200 MHz / (199 + 1)  en el contador del TIM3 */
#define LED_RGB_BREATH_TABLE_SIZE 2000U /* 2000 pasos / 1000 Hz = 2 s por respiracion */
#define LED_RGB_ANODO_COMUN       1     /* Tipo de LED: 1 = anodo comun (comun a 3.3 V); 0 = catodo comun (comun a GND) */

/* Modos de funcionamiento del LED RGB */
typedef enum
{
    LED_RGB_MODO_FIJO = 0,          /* Brillo fijo por color (comando rgb) */
    LED_RGB_MODO_RESPIRACION        /* Brillo senoidal con DMA (comando rgbRespirar) */
} led_rgb_modo_t;

/* Estado actual del LED, para mostrarlo en la OLED y por UART */
typedef struct
{
    led_rgb_modo_t modo;            /* Modo actual */
    uint8_t r;                      /* Rojo  en % (0-100) */
    uint8_t g;                      /* Verde en % (0-100) */
    uint8_t b;                      /* Azul  en % (0-100) */
} led_rgb_estado_t;

/* Manejador del DMA (se usa en DMA1_Stream2_IRQHandler) */
extern DMA_HandleTypeDef hdma_tim3_up;

void led_rgb_init(void);                                  /* Configura pines, TIM3 y DMA */
void led_rgb_set_color(uint8_t r, uint8_t g, uint8_t b);  /* Modo fijo: brillo 0-100 % por color */
void led_rgb_respirar(uint8_t r, uint8_t g, uint8_t b);   /* Modo respiracion: 1 = respira, 0 = apagado */
void led_rgb_set_nivel(uint8_t porcentaje);               /* Nivel 0-100 % como verde-amarillo-rojo */
void led_rgb_apagar(void);                                /* Apaga los tres colores */
led_rgb_estado_t led_rgb_get_estado(void);                /* Lee el estado actual */

#endif /* LED_RGB_H */
