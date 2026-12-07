/* ============================================================================
 * app.c - Etapa 2: Recepcion por interrupcion e interprete de comandos
 *
 * Que hace este codigo:
 * Mejora la etapa anterior usando interrupciones para recibir teclas sin
 * frenar el programa. Cada letra que escribes se guarda en una fila
 * (buffer circular), se muestra en tu pantalla (eco) y al presionar Enter
 * se interpreta y ejecuta como un comando.
 * ============================================================================ */

/* Librerias estandar de C, drivers de la placa STM32 y modulos de comandos */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "stm32f411xe.h"
#include "stm32f4xx_hal.h"
#include "app.h"
#include "stm32f4xx_hal_cortex.h"
#include "stm32f4xx_hal_uart.h"
#include "system.h"
#include "cmd_parser.h"
#include "commands.h"

/* Constantes de configuracion */
#define TX_TIMEOUT_MS  100U  /* Tiempo maximo de espera al enviar texto */
#define RX_RING_SIZE   64U   /* Tamano de la fila de recepcion (debe ser potencia de 2) */
#define LINE_MAX_LEN   63U   /* Largo maximo de un comando escrito en consola */

/* Variables del puerto serie y del buffer circular de recepcion */
static UART_HandleTypeDef huart2;
static uint8_t rx_byte;                 /* Aqui cae cada tecla recien llegada */
static uint8_t rx_ring[RX_RING_SIZE];   /* Fila donde se acumulan las letras recibidas */
static volatile uint16_t rx_head = 0U;  /* Posicion donde escribe la interrupcion */
static volatile uint16_t rx_tail = 0U;  /* Posicion donde lee el bucle principal */
static volatile uint32_t rx_error_count = 0U;
static volatile uint32_t rx_last_error = 0U;

/* Variables para ir armando la linea de texto antes de presionar Enter */
static char line[LINE_MAX_LEN + 1U];
static uint16_t line_len = 0U;
static bool line_too_long = false;

/* Declaracion previa de las funciones internas */
static void uart2_init(void);
static void uart2_start_rx(void);
static void uart2_send_text(const char *text);
static void rx_ring_put(uint8_t byte_to_put);
static bool rx_ring_get(uint8_t *byte_to_get);
static void line_add_byte(uint8_t new_byte);
static void line_execute(void);

/* Va juntando letra por letra hasta que presionas Enter, y devuelve cada
   tecla a la pantalla (eco) para que veas lo que escribes. */
static void line_add_byte(uint8_t new_byte)
{
    static uint8_t previous_byte = 0U;

    /* Ignora el salto de linea doble (\r\n) que mandan algunas terminales */
    if ((new_byte == '\n') && (previous_byte == '\r')) {
        previous_byte = new_byte;
        return;
    }

    previous_byte = new_byte;

    /* Si presionaste Enter, salta de linea, ejecuta el comando y muestra '> ' */
    if ((new_byte == '\r') || (new_byte == '\n')) {
        uart2_send_text("\r\n");
        line_execute();
        uart2_send_text("> ");
    } else if (line_len < LINE_MAX_LEN) {
        /* Guarda la letra y la envia de vuelta para que aparezca en pantalla */
        line[line_len] = (char)new_byte;
        line_len++;
        (void)HAL_UART_Transmit(&huart2, &new_byte, 1U, TX_TIMEOUT_MS);
    } else {
        /* Marca aviso si escribiste mas caracteres de los permitidos */
        line_too_long = true;
    }
}

/* Toma la frase completa que escribiste, la separa en comando y argumentos,
   la ejecuta y limpia el espacio para la siguiente orden. */
static void line_execute(void)
{
    cmd_t cmd;
    char reply[96];

    if (line_too_long) {
        uart2_send_text("error: line too long\r\n");
    } else {
        line[line_len] = '\0'; /* Marca el final del texto en C */
        /* Si la linea no estaba vacia, busca el comando, lo ejecuta y responde */
        if (cmd_parse(line, &cmd)) {
            commands_execute(&cmd, reply, sizeof reply);
            uart2_send_text(reply);
            uart2_send_text("\r\n");
        }
    }
    line_len = 0U;
    line_too_long = false;
}

/* Se ejecuta una sola vez al encender la placa.
   Enciende el puerto serie, saluda y activa la escucha por interrupcion. */
void app_init(void)
{
    uart2_init();
    uart2_send_text("\r\nStage 2: interrupt reception.\r\n> "); 
    uart2_start_rx();
}

/* Se repite sin parar mientras la placa este encendida. */
void app_loop(void)
{
    static uint32_t reported_errors = 0U;
    uint8_t byte_aux;
    char msg[64];

    /* 1. Saca todas las letras pendientes de la fila y las pasa al armado de linea */
    while (rx_ring_get(&byte_aux)) {
        line_add_byte(byte_aux);
    }

    /* 2. Si ocurrio algun fallo en el cable o comunicacion, avisa en pantalla */
    if (rx_error_count != reported_errors) {
        reported_errors = rx_error_count;
        (void)snprintf(msg, sizeof msg, "\r\n[uart error 0x%02lX, reception restarted]\r\n",
                       (unsigned long)rx_last_error);
        uart2_send_text(msg);
    }
}

/* ---- Lado de la interrupcion (se ejecuta al instante cuando llega algo) ---- */

/* Atiende cualquier aviso del puerto USART2 y se lo pasa a la libreria HAL */
void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart2);
}

/* Se dispara sola cada vez que llega 1 byte: lo guarda en la fila y vuelve a escuchar */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        rx_ring_put(rx_byte);
        uart2_start_rx();
    }
}

/* Se dispara sola si hay ruido o error en la recepcion: cuenta el fallo y reactiva */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        rx_last_error = HAL_UART_GetError(huart);
        rx_error_count++;
        uart2_start_rx();
    }
}

/* ---- Funciones internas de configuracion y manejo de la fila ---- */

/* Configura los pines PA2/PA3, la velocidad 115200 y activa la interrupcion */
static void uart2_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    /* Enciende el reloj de USART2 y del puerto A */
    __HAL_RCC_USART2_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    /* Asigna los pines PA2 (TX) y PA3 (RX) al modulo USART2 */
    gpio.Pin = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &gpio);

    /* Configura formato 115200 baudios, 8 bits, sin paridad */
    huart2.Instance = USART2;
    huart2.Init.BaudRate = 115200U;
    huart2.Init.WordLength = UART_WORDLENGTH_8B;
    huart2.Init.StopBits = UART_STOPBITS_1;
    huart2.Init.Parity = UART_PARITY_NONE;
    huart2.Init.Mode = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;
    
    if (HAL_UART_Init(&huart2) != HAL_OK) {
        Error_Handler();
    }

    /* Activa la interrupcion en el procesador con prioridad alta (nivel 2) */
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
}

/* Deja lista la orden para recibir el siguiente byte por interrupcion */
static void uart2_start_rx(void)
{
    (void)HAL_UART_Receive_IT(&huart2, &rx_byte, 1U);
}

/* Envia un texto completo por el puerto serie esperando a que termine de salir */
static void uart2_send_text(const char *text)
{
    (void)HAL_UART_Transmit(&huart2, (const uint8_t *)text, (uint16_t)strlen(text), TX_TIMEOUT_MS);
}

/* Mete una letra al final de la fila circular (si esta llena, la descarta) */
static void rx_ring_put(uint8_t byte_to_put)
{
    uint16_t next = (uint16_t)((rx_head + 1U) & (RX_RING_SIZE - 1U));

    if (next != rx_tail) {
        rx_ring[rx_head] = byte_to_put;
        rx_head = next; 
    }
}

/* Saca la letra mas antigua de la fila circular; devuelve false si no hay nada */
static bool rx_ring_get(uint8_t *byte_to_get)