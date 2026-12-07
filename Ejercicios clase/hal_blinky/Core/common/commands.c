/* ============================================================================
 * commands.c - Ejecutor de ordenes de la consola (sin codigo UART)
 *
 * Que hace este codigo:
 * Recibe el comando ya separado en nombre y argumentos (desde cmd_parser),
 * decide que accion debe hacer la placa (mostrar ayuda, cambiar la velocidad
 * del LED LD2, repetir texto o ajustar el brillo del PWM) y prepara la frase
 * de respuesta para enviarla de vuelta a tu pantalla.
 * ============================================================================ */

/* Librerias estandar de C, HAL de STM32 y modulos propios del proyecto */
#include <stdio.h>
#include <stdlib.h>
#include "stm32f4xx_hal.h"
#include "commands.h"
#include "heartbeat.h"
#include "pwm.h"

/* Declaracion previa de las funciones internas para cada comando con parametros */
static void cmd_blink(const cmd_t *cmd, char *reply, size_t size);
static void cmd_echo(const cmd_t *cmd, char *reply, size_t size);
static void cmd_pwm(const cmd_t *cmd, char *reply, size_t size);

/* Funcion principal: revisa que comando llego, lo ejecuta y guarda la respuesta en 'reply' */
void commands_execute(const cmd_t *cmd, char *reply, size_t size)
{
    /* Si escribiste demasiados argumentos, avisa el error y sale de inmediato */
    if (cmd->too_many_args) {
        (void)snprintf(reply, size, "error: too many arguments");
        return;
    }

    /* Elige que hacer segun el codigo interno del comando */
    switch (cmd->id) {
    case CMD_INFO:
        /* Muestra cuanto tiempo lleva encendida la placa y el periodo actual del parpadeo */
        (void)snprintf(reply, size, "uptime %lu ms, blink %lu ms",
                       (unsigned long)HAL_GetTick(), (unsigned long)heartbeat_get_period());
        break;

    case CMD_BLINK:
        /* Llama a la funcion que cambia la velocidad del LED LD2 */
        cmd_blink(cmd, reply, size);
        break;

    case CMD_ECHO:
        /* Llama a la funcion que repite en pantalla lo que escribiste */
        cmd_echo(cmd, reply, size);
        break;

    case CMD_HELP:
        /* Muestra la lista de todos los comandos disponibles y como usarlos */
        (void)snprintf(reply, size, "commands: help, info, blink <ms>, echo <text>, pwm <0..100>");
        break;

    case CMD_PWM:
        /* Llama a la funcion que ajusta el porcentaje del PWM */
        cmd_pwm(cmd, reply, size);
        break;

    case CMD_UNKNOWN:
    default:
        /* Si escribiste una palabra que no existe en la tabla, avisa que no la conoce */
        (void)snprintf(reply, size, "error: unknown command '%s' (type help)", cmd->name);
        break;
    }
}

/* Comando "blink <ms>": revisa que el numero sea valido y cambia el ritmo de LD2 */
static void cmd_blink(const cmd_t *cmd, char *reply, size_t size)
{
    char *end = NULL;
    long period_ms;

    /* Debe recibir exactamente 1 dato (los milisegundos) */
    if (cmd->argc != 1U) {
        (void)snprintf(reply, size, "usage: blink <ms>");
        return;
    }

    /* Convierte el texto escrito (ej. "200") a un numero entero */
    period_ms = strtol(cmd->argv[0], &end, 10);

    /* Valida que sea un numero puro y que este dentro del rango permitido */
    if ((end == cmd->argv[0]) || (*end != '\0')) {
        (void)snprintf(reply, size, "error: '%s' is not a number", cmd->argv[0]);
    } else if ((period_ms < 0L) || !heartbeat_set_period((uint32_t)period_ms)) {
        (void)snprintf(reply, size, "error: blink accepts %u to %u ms", HEARTBEAT_MIN_MS, HEARTBEAT_MAX_MS);
    } else {
        (void)snprintf(reply, size, "ok: blink %ld ms", period_ms);
    }
}

/* Comando "echo <texto>": junta todas las palabras escritas y las devuelve separadas por espacio */
static void cmd_echo(const cmd_t *cmd, char *reply, size_t size)
{
    size_t used = 0U; /* Lleva la cuenta de cuantas letras llevamos escritas en 'reply' */

    reply[0] = '\0';  /* Si no escribiste nada despues de echo, devuelve texto vacio */

    for (uint8_t i = 0U; i < cmd->argc; i++) {
        /* Pega cada palabra en 'reply', agregando un espacio antes de cada palabra nueva */
        int written = snprintf(&reply[used], size - used, "%s%s",
                               (i == 0U) ? "" : " ", cmd->argv[i]);

        /* Si se llena el espacio de respuesta, detiene el ciclo para no desbordar memoria */
        if ((written < 0) || ((size_t)written >= (size - used))) {
            break;
        }
        used += (size_t)written;
    }
}

/* Comando "pwm <0..100>": revisa que el porcentaje sea valido y ajusta la salida PWM */
static void cmd_pwm(const cmd_t *cmd, char *reply, size_t size)
{
    char *end = NULL;
    long percent;

    /* Debe recibir exactamente 1 dato (el porcentaje de 0 a 100) */
    if (cmd->argc != 1U) {
        (void)snprintf(reply, size, "usage: pwm <0..100>");
        return;
    }

    /* Convierte el texto escrito (ej. "50") a un numero entero */
    percent = strtol(cmd->argv[0], &end, 10);

    /* Valida que sea un numero, que este entre 0 y 100, y que el PWM este encendido */
    if ((end == cmd->argv[0]) || (*end != '\0')) {
        (void)snprintf(reply, size, "error: '%s' is not a number", cmd->argv[0]);
    } else if ((percent < 0L) || (percent > 100L)) {
        (void)snprintf(reply, size, "error: pwm accepts 0 to 100 %%");
    } else if (!pwm_set_duty((uint32_t)percent)) {
        (void)snprintf(reply, size, "error: pwm is not started in this application");
    } else {
        (void)snprintf(reply, size, "ok: pwm %ld %%", percent);
    }
}