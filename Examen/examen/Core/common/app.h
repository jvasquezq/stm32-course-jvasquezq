/* ============================================================================
 * Core/common/app.h - Puente entre el arranque del sistema y cada etapa
 *
 * Que hace este codigo:
 * Sirve como un "menu" compartido para que main.c sepa que funciones existen
 * en la aplicacion sin importar en que etapa del curso estemos (Etapa 0, 1,
 * 2, 3 o 4). Todas las etapas usan exactamente estos dos mismos nombres.
 * ============================================================================ */

/* Seguro anti-duplicados: evita que este archivo se cargue dos veces por error
   si varios archivos .c lo incluyen al mismo tiempo. */
#ifndef APP_H
#define APP_H

/* Avisa al compilador que existe una funcion de arranque inicial.
   Se ejecuta una sola vez en main.c despues de encender el reloj y el LED LD2. */
void app_init(void);

/* Avisa al compilador que existe una funcion de trabajo continuo.
   Se repite sin parar dentro del bucle infinito while (1) de main.c. */
void app_loop(void);

#endif /* Cierra el seguro anti-duplicados iniciado arriba */