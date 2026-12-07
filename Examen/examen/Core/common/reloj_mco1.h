#ifndef RELOJ_MCO1_H
#define RELOJ_MCO1_H

/* Incluye las definiciones de registros y funciones HAL del microcontrolador STM32F4 */
#include "stm32f4xx_hal.h"

/* Enumeracion (lista de nombres claros) con las 3 senales internas que pide el examen
 * para medir en el osciloscopio a traves del pin PA8 (MCO1) */
typedef enum {
    MCO1_FUENTE_HSI = 0,   /* Oscilador interno RC de 16 MHz */
    MCO1_FUENTE_LSE,       /* Cristal externo de baja frecuencia de 32.768 kHz */
    MCO1_FUENTE_PLL        /* Reloj principal multiplicado de 100 MHz */
} mco1_fuente_t;

/* Arranca el sistema a 100 MHz, enciende HSI/LSE/PLL y saca la senal por PA8 */
void reloj_mco1_init(void);

/* Funcion publica para que el puerto serial cambie entre HSI, LSE o PLL en vivo */
void reloj_mco1_set_fuente(mco1_fuente_t fuente);

/* Funcion publica para que el puerto serial cambie el divisor (1, 2, 3, 4 o 5) en vivo */
void reloj_mco1_set_prescaler(uint8_t div);

/* Consultas para mostrar la configuracion actual por UART (comando mcoEstado) */
mco1_fuente_t reloj_mco1_get_fuente(void);
uint8_t reloj_mco1_get_prescaler(void);

#endif /* RELOJ_MCO1_H */