/* ============================================================================
 * heartbeat.h - Interfaz publica para el parpadeo del LED de estado (LD2)
 *
 * Que hace este codigo:
 * Sirve como el "control remoto" del LED LD2 para el resto del programa.
 * Define los limites de velocidad permitidos (entre 50 ms y 5000 ms) y avisa
 * a main.c y commands.c que funciones existen para encender el parpadeo,
 * cambiar su ritmo o consultar a que velocidad va actualmente.
 * ============================================================================ */

/* Seguro anti-duplicados: evita que este archivo se cargue dos veces por error */
#ifndef HEARTBEAT_H
#define HEARTBEAT_H

/* Tipos basicos de C: booleanos (true/false) y enteros sin signo */
#include <stdbool.h>
#include <stdint.h>

/* Limites de seguridad para el tiempo de parpadeo en milisegundos */
#define HEARTBEAT_MIN_MS    50U    /* Minimo permitido: parpadeo muy rapido (50 ms) */
#define HEARTBEAT_MAX_MS    5000U  /* Maximo permitido: parpadeo muy lento (5 segundos) */

/* Arranca el temporizador y comienza el parpadeo inicial del LED cada 'toggle_ms' */
void     heartbeat_init(uint32_t toggle_ms);

/* Cambia la velocidad del parpadeo en vivo; devuelve false si esta fuera de rango */
bool     heartbeat_set_period(uint32_t toggle_ms);

/* Devuelve cada cuantos milisegundos esta cambiando de estado el LED ahora */
uint32_t heartbeat_get_period(void);

#endif /* Cierra el seguro anti-duplicados */