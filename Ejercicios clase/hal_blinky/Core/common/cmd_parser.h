/* ============================================================================
 * cmd_parser.h - Definicion de la estructura de un comando y su traductor
 *
 * Que hace este codigo:
 * Es el "molde" compartido entre quien lee el texto (cmd_parser.c) y quien
 * ejecuta las ordenes (commands.c). Aqui se definen la lista de comandos que
 * existen en el sistema y la ficha (cmd_t) donde se guarda un comando ya
 * separado en nombre y argumentos.
 * ============================================================================ */

/* Seguro anti-duplicados: evita que este archivo se cargue dos veces por error */
#ifndef CMD_PARSER_H
#define CMD_PARSER_H

/* Tipos basicos de C: booleanos (true/false) y enteros de tamano exacto */
#include <stdbool.h>
#include <stdint.h>

/* Cantidad maxima de datos o parametros que puede llevar un solo comando */
#define CMD_MAX_ARGS  4U

/* Lista numerada con los codigos internos de todos los comandos del sistema */
typedef enum {
    CMD_HELP,     /* Mostrar lista de ayuda */
    CMD_INFO,     /* Ver informacion de la placa */
    CMD_BLINK,    /* Consultar o cambiar velocidad del LED LD2 */
    CMD_ECHO,     /* Repetir texto en pantalla */
    CMD_PWM,      /* Cambiar brillo/ciclo util de la salida PWM */
    CMD_UNKNOWN   /* Marca que la palabra escrita no corresponde a ningun comando */
} cmd_id_t;

/* Ficha completa donde queda guardado un comando despues de analizar el texto */
typedef struct {
    cmd_id_t    id;                  /* Codigo interno del comando (o CMD_UNKNOWN si no existe) */
    const char *name;                /* La primera palabra escrita por el usuario (ej. "pwm") */
    uint8_t     argc;                /* Cuantos argumentos se escribieron despues del nombre */
    const char *argv[CMD_MAX_ARGS];  /* Lista con cada argumento por separado (ej. "50") */
    bool        too_many_args;       /* true si el usuario escribio mas de 4 argumentos */
} cmd_t;

/* Avisa al resto del proyecto que existe la funcion cmd_parse().
   Corta 'line' en palabras y rellena la ficha 'cmd'; devuelve false si estaba vacia. */
bool cmd_parse(char *line, cmd_t *cmd);

#endif /* Cierra el seguro anti-duplicados */