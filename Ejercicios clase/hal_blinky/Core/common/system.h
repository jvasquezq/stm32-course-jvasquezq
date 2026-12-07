/* ============================================================================
 * system.h - Interfaz del reloj principal y seguridad del sistema
 *
 * Que hace este codigo:
 * Sirve como el "manual de encendido" compartido para que cualquier archivo
 * del proyecto pueda arrancar el reloj principal de la placa al inicio o
 * llamar a la parada de emergencia si algun componente falla al configurarse.
 * ============================================================================ */

/* Seguro anti-duplicados: evita que este archivo se cargue dos veces por error */
#ifndef SYSTEM_H
#define SYSTEM_H

/* Enciende el reloj interno (16 MHz) que le da ritmo a toda la placa */
void SystemClock_Config(void);

/* Parada de emergencia: apaga las interrupciones y frena el programa de forma segura */
void Error_Handler(void);

#endif /* Cierra el seguro anti-duplicados */