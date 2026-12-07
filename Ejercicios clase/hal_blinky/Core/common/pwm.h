/* ============================================================================
 * pwm.h - Interfaz publica para el control de la salida PWM (PA6 / D12)
 *
 * Que hace este codigo:
 * Sirve como punto de conexion para que otros archivos (como app.c y
 * commands.c) puedan encender, ajustar o consultar la salida PWM sin
 * necesidad de conocer como funciona el temporizador TIM3 por dentro.
 * ============================================================================ */

/* Seguro anti-duplicados: evita que este archivo se cargue dos veces por error */
#ifndef PWM_H
#define PWM_H

/* Tipos basicos de C: booleanos (true/false) y enteros sin signo */
#include <stdbool.h>
#include <stdint.h>

/* Prepara el pin PA6 y el temporizador TIM3 a 1 kHz, dejando la salida en 0 % */
void     pwm_init(void);

/* Cambia el porcentaje de encendido (0 a 100 %); devuelve false si el valor
   se pasa de 100 o si todavia no se ha llamado a pwm_init() */
bool     pwm_set_duty(uint32_t percent);

/* Devuelve el ultimo porcentaje configurado (de 0 a 100) */
uint32_t pwm_get_duty(void);

#endif /* Cierra el seguro anti-duplicados */