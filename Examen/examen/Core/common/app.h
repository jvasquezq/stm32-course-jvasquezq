/* ============================================================================
 * Core/common/app.h - Puente entre main.c y la aplicacion del examen
 *
 * Que hace este codigo:
 * Sirve como un "menu" compartido para que main.c sepa que funciones existen
 * en la aplicacion. main.c solo llama app_init() una vez y app_loop() siempre.
 * ============================================================================ */

/* Seguro anti-duplicados: evita que este archivo se cargue dos veces */
#ifndef APP_H
#define APP_H

#include <stdint.h>

/* Arranque: configura reloj, LED de estado, UART, RTC, ADC, RGB y OLED (una sola vez) */
void app_init(void);

/* Trabajo continuo: atiende comandos UART, boton SW, lectura del RTC y la OLED */
void app_loop(void);

/* Cambia la pantalla de la OLED: 0 = joystick, 1 = fecha, 2 = RGB (comando 'oled') */
void app_set_pantalla(uint8_t pantalla);

#endif /* Cierra el seguro anti-duplicados iniciado arriba */
