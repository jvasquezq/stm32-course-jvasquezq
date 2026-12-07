/* ============================================================================
 * uart_comandos.h - Consola de comandos por USART2 (PA2=TX, PA3=RX) con DMA
 * ============================================================================ */

#ifndef UART_COMANDOS_H
#define UART_COMANDOS_H

#include <stdint.h>
#include "stm32f4xx_hal.h"

#define UART_BAUDIOS          115200U  /* Velocidad del puerto serial */
#define UART_RX_DMA_TAM       64U      /* Tamano del buffer circular de recepcion del DMA */
#define UART_LINEA_TAM        64U      /* Largo maximo de un comando */
#define UART_TX_TAM           256U     /* Largo maximo de un mensaje de respuesta */

/* Manejadores usados por stm32f4xx_it.c */
extern UART_HandleTypeDef huart2;
extern DMA_HandleTypeDef  hdma_usart2_rx;
extern DMA_HandleTypeDef  hdma_usart2_tx;

/* Configura USART2, sus dos DMA y deja la recepcion activa */
void uart_comandos_init(void);

/* Si llego un comando completo, lo interpreta y responde (llamar en app_loop) */
void uart_comandos_loop(void);

/* Envia un texto con formato tipo printf usando el DMA de transmision */
void uart_printf(const char *formato, ...);

#endif /* UART_COMANDOS_H */
