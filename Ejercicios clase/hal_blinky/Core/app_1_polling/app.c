/* ============================================================================
 * app.c - Etapa 1: Comunicacion serie (UART) por espera activa (Polling)
 *
 * Que hace este codigo:
 * Configura el puerto serie USART2 para hablar con la computadora por USB.
 * Cada segundo envia un mensaje ("tick") para avisar que el programa sigue
 * vivo, y revisa si escribiste algo en el teclado para devolverte la letra
 * y su codigo en hexadecimal.
 *
 * ============================================================================ */

/* Librerias estandar de C y drivers de la placa STM32 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "stm32f411xe.h"
#include "stm32f4xx_hal.h"
#include "app.h"
#include "stm32f4xx_hal_def.h"
#include "stm32f4xx_hal_gpio.h"
#include "stm32f4xx_hal_gpio_ex.h"
#include "stm32f4xx_hal_rcc.h"
#include "stm32f4xx_hal_uart.h"
#include "system.h"

/* Tiempos de espera en milisegundos */
#define TX_TIMEOUT_MS  100U   /* Tiempo maximo para terminar de enviar un mensaje */
#define RX_TIMEOUT_MS  10U    /* Tiempo que se queda esperando recibir una tecla */
#define TICK_PERIOD_MS 1000U  /* Cada cuanto tiempo (1 segundo) imprime el mensaje de "tick" */

/* Variable principal que guarda la configuracion y el estado del puerto USART2 */
static UART_HandleTypeDef huart2;

/* Declaracion previa de las funciones internas de este archivo */
static void uart2_init(void);
static void uart2_send_text(const char *text);

/* Se ejecuta una sola vez al encender la placa.
   Prepara el puerto serie y manda el mensaje de bienvenida a la pantalla. */
void app_init(void)
{
    uart2_init();
    uart2_send_text("\r\nStage 1: polling. Type something.\r\n"); 
}

/* Se repite sin parar mientras la placa este encendida. */
void app_loop(void)
{
    static uint32_t last_tick_ms = 0U; /* Guarda el momento del ultimo mensaje enviado */
    static uint32_t tick_count = 0U;   /* Cuenta cuantos segundos han pasado */
    uint8_t byte_aux;                  /* Guarda temporalmente la letra que llega del PC */
    char msg[40];                      /* Espacio de texto para armar los mensajes */

    /* 1. Revisa si ya paso 1 segundo para enviar el mensaje de estado */
    if ((HAL_GetTick() - last_tick_ms) >= TICK_PERIOD_MS) {
        last_tick_ms = HAL_GetTick();
        tick_count++;
        /* Arma el texto con el numero de tick y el tiempo exacto */
        (void)snprintf(msg, sizeof msg, "tick %lu at %lu ms\r\n", (unsigned long)tick_count, (unsigned long)last_tick_ms);
        uart2_send_text(msg);
    }

    /* 2. Espera hasta 10 ms por si llega una letra desde la computadora */
    if (HAL_UART_Receive(&huart2, &byte_aux, 1U, RX_TIMEOUT_MS) == HAL_OK) {
        /* Si es una letra o simbolo visible la muestra; si no, pone un punto '.' */
        char shown = ((byte_aux >= 0x20U) && (byte_aux < 0x7FU)) ? (char)byte_aux : '.';
        (void)snprintf(msg, sizeof msg, "rx: '%c' 0x%02X\r\n", shown, byte_aux);
        uart2_send_text(msg);
    }
}

/* Enciende y configura el hardware del puerto serie USART2 */
static void uart2_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    /* Activa la energia (reloj) para el modulo USART2 y el puerto de pines A */
    __HAL_RCC_USART2_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    /* Configura los pines PA2 (enviar/TX) y PA3 (recibir/RX) en modo funcion alterna */
    gpio.Pin = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &gpio);

    /* Configura las reglas de comunicacion: velocidad 115200, 8 bits de datos, sin paridad */
    huart2.Instance = USART2;
    huart2.Init.BaudRate = 115200U;
    huart2.Init.WordLength = UART_WORDLENGTH_8B;
    huart2.Init.StopBits = UART_STOPBITS_1;
    huart2.Init.Parity = UART_PARITY_NONE;
    huart2.Init.Mode = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;
    
    /* Aplica la configuracion; si algo falla, detiene el programa por seguridad */
    if (HAL_UART_Init(&huart2) != HAL_OK) {
        Error_Handler();
    }
}

/* Funcion de ayuda para enviar una frase completa por el puerto serie.
   El procesador espera aqui hasta que todas las letras hayan salido. */
static void uart2_send_text(const char *text)
{
    (void)HAL_UART_Transmit(&huart2, (const uint8_t *)text, (uint16_t)strlen(text), TX_TIMEOUT_MS);
}