/* ============================================================================
 * cmd_parser.c - Traductor de texto a comandos (puro C, sin hardware)
 *
 * Que hace este codigo:
 * Toma la frase completa que escribiste en la consola (por ejemplo:
 * "pwm 50") y la corta en palabras sueltas. La primera palabra la busca
 * en una lista de comandos conocidos para saber cual es, y las palabras
 * siguientes las guarda como sus datos o argumentos.
 *
 * ============================================================================ */

/* Libreria estandar de texto (para comparar palabras) y cabecera propia */
#include <string.h>
#include "cmd_parser.h"

/* Estructura que une el texto escrito en consola con su identificador interno */
typedef struct {
    const char *name; /* Palabra que escribe el usuario (ej. "pwm") */
    cmd_id_t    id;   /* Codigo interno para el programa (ej. CMD_PWM) */
} cmd_entry_t;

/* Diccionario con todos los comandos validos que entiende la placa */
static const cmd_entry_t cmd_table[] = {
    { "help",  CMD_HELP  },
    { "info",  CMD_INFO  },
    { "blink", CMD_BLINK },
    { "echo",  CMD_ECHO  },
    { "pwm",   CMD_PWM   },
};

/* Calcula automaticamente cuantos comandos hay registrados en la tabla */
#define CMD_TABLE_LEN  (sizeof cmd_table / sizeof cmd_table[0])

/* Declaracion previa de la funcion de ayuda para detectar espacios */
static bool is_separator(char c);

/* Corta la linea de texto en palabras, identifica el comando principal
   y guarda los argumentos en la estructura 'cmd'. Devuelve false si estaba vacia. */
bool cmd_parse(char *line, cmd_t *cmd)
{
    const char *words[CMD_MAX_ARGS + 1U]; /* Lista temporal para apuntar a cada palabra */
    uint8_t word_count = 0U;              /* Contador de palabras encontradas */
    char *cursor = line;                  /* Puntero que va recorriendo la frase letra por letra */

    cmd->too_many_args = false;

    /* 1. Recorre toda la frase y corta cada palabra reemplazando espacios por '\0' */
    while (*cursor != '\0') {
        if (is_separator(*cursor)) {
            /* Si encuentra un espacio o salto, lo convierte en fin de palabra y avanza */
            *cursor = '\0';
            cursor++;
        } else if (word_count == (CMD_MAX_ARGS + 1U)) {
            /* Si escribiste mas argumentos de los permitidos, activa el aviso y frena */
            cmd->too_many_args = true;
            break;
        } else {
            /* Anota donde empieza esta nueva palabra y avanza hasta que termine */
            words[word_count] = cursor;
            word_count++;
            while ((*cursor != '\0') && !is_separator(*cursor)) {
                cursor++;
            }
        }
    }

    /* Si solo presionaste Enter sin escribir texto, avisa que la linea estaba vacia */
    if (word_count == 0U) {
        return false;
    }

    /* 2. Busca la primera palabra en el diccionario de comandos conocidos */
    cmd->name = words[0];
    cmd->id = CMD_UNKNOWN; /* Por defecto asume que no lo conoce */
    for (size_t i = 0U; i < CMD_TABLE_LEN; i++) {
        if (strcmp(words[0], cmd_table[i].name) == 0) {
            cmd->id = cmd_table[i].id; /* Coincidio: guarda su codigo interno */
            break;
        }
    }

    /* 3. Guarda todas las palabras sobrantes como los argumentos del comando */
    cmd->argc = (uint8_t)(word_count - 1U);
    for (uint8_t i = 0U; i < cmd->argc; i++) {
        cmd->argv[i] = words[i + 1U];
    }
    return true;
}

/* Revisa si una letra es un espacio en blanco, tabulador o salto de linea */
static bool is_separator(char c)
{
    return (c == ' ') || (c == '\t') || (c == '\r') || (c == '\n');
}