/* ============================================================================
 * commands.h - Interfaz del ejecutor de comandos
 *
 * Que hace este codigo:
 * Sirve como punto de conexion entre la aplicacion (app.c) y el modulo que
 * ejecuta las ordenes (commands.c). Le avisa al resto del programa que existe
 * una funcion para ejecutar un comando ya analizado y obtener una respuesta
 * en texto.
 * ============================================================================ */

/* Seguro anti-duplicados: evita que este archivo se cargue dos veces por error */
#ifndef COMMANDS_H
#define COMMANDS_H

/* Necesario para usar el tipo 'size_t' (tamano en bytes del texto de respuesta) */
#include <stddef.h>

/* Incluye la definicion de 'cmd_t' (la ficha donde viene guardado el comando) */
#include "cmd_parser.h"

/* Ejecuta la orden guardada en 'cmd' y escribe el mensaje de resultado en 'reply'
   (una sola linea de texto, sin exceder el tamano 'reply_size'). */
void commands_execute(const cmd_t *cmd, char *reply, size_t reply_size);

#endif /* Cierra el seguro anti-duplicados */