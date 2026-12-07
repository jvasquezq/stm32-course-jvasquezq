#ifndef LED_RGB_H                   /* Evita que el archivo se incluya dos veces en la compilacion */
#define LED_RGB_H                   /* Define la etiqueta de proteccion contra inclusion multiple */
#define LED_RGB_PWM_PERIOD    999U  /* Resolucion de 1000 pasos (0 a 999) - usar este mismo valor en Paso 2 */
#define LED_RGB_PWM_PRESCALER 99U   /* Ajustar segun tu reloj: 15U (16 MHz), 83U (84 MHz) o 99U (100 MHz) */
#define LED_RGB_BREATH_TABLE_SIZE 2000U /* 2000 / 1000 Hz = 2.0 s por respiracion */

#include <stdint.h>                 /* Incluye tipos enteros estandar como uint8_t */

#define LED_RGB_ANODO_COMUN   0U    /* 0 = catodo comun (comun a GND); 1 = anodo comun (comun a 3.3V) */

void led_rgb_init(void);            /* Prototipo: configura pines PA6, PA7, PB1 y PWM en TIM3 */
void led_rgb_set_color(uint8_t r, uint8_t g, uint8_t b); /* Prototipo: fija intensidad manual (0-255) por color */
void led_rgb_set_nivel(uint8_t porcentaje);              /* Prototipo: convierte un nivel (0-100%) a color verde-amarillo-rojo */
void led_rgb_apagar(void);          /* Prototipo: apaga los tres canales del LED RGB */

/* Activa (1) o desactiva (0) la respiracion en cada canal del LED RGB */
void led_rgb_set_breath_colors(uint8_t rojo, uint8_t verde, uint8_t azul);

#endif /* LED_RGB_H */              /* Cierra la proteccion contra inclusion multiple */