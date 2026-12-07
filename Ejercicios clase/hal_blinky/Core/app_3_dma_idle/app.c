/* ============================================================================
 * app_3_dma_idle/app.c - Etapa 3: Recepcion automatica por DMA y linea IDLE
 *
 * Que hace este codigo:
 * Usa el DMA (un asistente de hardware) para guardar lo que escribes
 * directamente en la memoria sin molestar al procesador con cada letra.
 * El programa solo recibe un aviso cuando dejas de escribir un instante
 * (linea IDLE) o cuando se llena el espacio de memoria (TC), e imprime
 * en pantalla todo el bloque recibido de golpe.
 * ============================================================================ */

/* Librerias estandar de C y drivers de la placa STM32 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "stm32f4xx_hal.h"
#include "app.h"
#include "system.h"

/* Constantes de configuracion */
#define TX_TIMEOUT_MS  100U  /* Tiempo maximo de espera al enviar texto */
#define RX_DMA_SIZE     32U  /* Tamano del espacio de memoria donde guarda el DMA */

/* Variables del puerto serie y del canal DMA de recepcion */
static UART_HandleTypeDef huart2;
static DMA_HandleTypeDef hdma_usart2_rx; /* Controlador del DMA que mueve los datos */
static uint8_t rx_dma_buf[RX_DMA_SIZE];  /* Buzon de memoria donde el DMA deja las letras */

/* Banderas y datos que la interrupcion le entrega al bucle principal */
static volatile bool rx_event_ready = false; /* Avisa que ya llego un paquete de texto */
static volatile uint16_t rx_event_size = 0U; /* Cuantas letras llegaron en el paquete */
static volatile uint32_t rx_event_type = 0U; /* Por que termino: por pausa (IDLE) o lleno (TC) */
static volatile uint32_t rx_error_count = 0U;
static volatile uint32_t rx_last_error = 0U;

/* Declaracion previa de las funciones internas */
static void uart2_init(void);
static void uart2_start_rx(void);
static void uart2_send_text(const char *text);
static void print_block(uint32_t event_type, uint16_t size);
static void event_name(uint32_t event_type, char *name, size_t name_size);

/* Se ejecuta una sola vez al encender la placa.
   Configura el puerto serie y el DMA, saluda y pone al DMA a escuchar. */
void app_init(void)
{
    uart2_init();
    uart2_send_text("\r\nStage 3: DMA reception, ended by IDLE.\r\n");
    uart2_start_rx();
}

/* Se repite sin parar mientras la placa este encendida. */
void app_loop(void)
{
    static uint32_t reported_errors = 0U;
    char msg[64];

    /* 1. Si el DMA aviso que ya termino de recibir un bloque, lo muestra en pantalla */
    if (rx_event_ready) {
        uint16_t size_aux;
        uint32_t type_aux;

        /* Apaga interrupciones un microsegundo para copiar los datos sin que cambien a mitad */
        __disable_irq();
        size_aux = rx_event_size;
        type_aux = rx_event_type;
        rx_event_ready = false;
        __enable_irq();

        print_block(type_aux, size_aux);
    }

    /* 2. Si hubo algun error de comunicacion, lo avisa en pantalla */
    if (rx_error_count != reported_errors) {
        reported_errors = rx_error_count;
        (void)snprintf(msg, sizeof msg, "\r\n[uart error 0x%02lX, reception restarted]\r\n",
                       (unsigned long)rx_last_error);
        uart2_send_text(msg);
    }
}

/* ---- Lado de las interrupciones (avisos rapidos del hardware) ---- */

/* Atiende los avisos del puerto serie (como la pausa IDLE o errores) */
void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart2);
}

/* Atiende los avisos del DMA (como cuando se llena el buzon de 32 bytes) */
void DMA1_Stream5_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_rx);
}

/* Se ejecuta sola dentro de HAL_UART_Init(): enciende relojes, configura pines,
   prepara el canal DMA y activa las interrupciones del sistema. */
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
    GPIO_InitTypeDef gpio = {0};

    if (huart->Instance != USART2) {
        return;
    }

    /* 1. Enciende la energia (reloj) de USART2, pines A y controlador DMA1 */
    __HAL_RCC_USART2_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();

    /* 2. Conecta los pines PA2 (TX) y PA3 (RX) al modulo USART2 */
    gpio.Pin       = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_PULLUP;
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &gpio);

    /* 3. Configura el canal del DMA para mover bytes del puerto serie a la memoria */
    hdma_usart2_rx.Instance                 = DMA1_Stream5;
    hdma_usart2_rx.Init.Channel             = DMA_CHANNEL_4;
    hdma_usart2_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY;
    hdma_usart2_rx.Init.PeriphInc           = DMA_PINC_DISABLE; /* Lee siempre del mismo registro UART */
    hdma_usart2_rx.Init.MemInc              = DMA_MINC_ENABLE;  /* Avanza casilla por casilla en el arreglo */
    hdma_usart2_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart2_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
    hdma_usart2_rx.Init.Mode                = DMA_NORMAL;        /* Se detiene al llenar los 32 bytes */
    hdma_usart2_rx.Init.Priority            = DMA_PRIORITY_HIGH;
    hdma_usart2_rx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_usart2_rx) != HAL_OK) {
        Error_Handler();
    }
    /* Une el puerto serie con su canal DMA */
    __HAL_LINKDMA(huart, hdmarx, hdma_usart2_rx);

    /* 4. Activa las interrupciones del DMA y de USART2 en el procesador */
    HAL_NVIC_SetPriority(DMA1_Stream5_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(DMA1_Stream5_IRQn);
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
}

/* Se dispara sola cuando deja de llegar texto (IDLE) o se llena el buzon (TC).
   Guarda cuantos bytes llegaron y vuelve a activar el DMA de inmediato. */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart->Instance == USART2) {
        rx_event_size = Size;
        rx_event_type = HAL_UARTEx_GetRxEventType(huart);
        rx_event_ready = true;
        uart2_start_rx(); /* Pone el DMA a escuchar desde el principio del buzon */
    }
}

/* Se dispara sola si hay un fallo de recepcion: anota el error y reactiva el DMA */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        rx_last_error = HAL_UART_GetError(huart);
        rx_error_count++;
        uart2_start_rx();
    }
}

/* ---- Funciones internas ---- */

/* Configura la velocidad (115200) y el formato del puerto serie USART2 */
static void uart2_init(void)
{
    huart2.Instance          = USART2;
    huart2.Init.BaudRate     = 115200U;
    huart2.Init.WordLength   = UART_WORDLENGTH_8B;
    huart2.Init.StopBits     = UART_STOPBITS_1;
    huart2.Init.Parity       = UART_PARITY_NONE;
    huart2.Init.Mode         = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&huart2) != HAL_OK) {
        Error_Handler();
    }
}

/* Ordena al DMA recibir datos hasta detectar pausa (IDLE) o llenar el buzon */
static void uart2_start_rx(void)
{
    if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_dma_buf, RX_DMA_SIZE) == HAL_OK) {
        /* Apaga el aviso de "mitad de buzon lleno" (HT) porque no lo necesitamos */
        __HAL_DMA_DISABLE_IT(&hdma_usart2_rx, DMA_IT_HT);
    }
}

/* Envia un texto por el puerto serie esperando a que termine de salir */
static void uart2_send_text(const char *text)
{
    (void)HAL_UART_Transmit(&huart2, (const uint8_t *)text, (uint16_t)strlen(text), TX_TIMEOUT_MS);
}

/* Arma y envia el resumen del paquete recibido: [EVENTO cantidad bytes] 'texto' */
static void print_block(uint32_t event_type, uint16_t size)
{
    char name[5];
    char text[RX_DMA_SIZE + 1U];
    char msg[RX_DMA_SIZE + 32U];

    if (size > RX_DMA_SIZE) {
        size = RX_DMA_SIZE; /* Proteccion para no leer fuera del arreglo */
    }
    /* Copia las letras recibidas; si hay teclas invisibles (como Enter), pone un '.' */
    for (uint16_t i = 0U; i < size; i++) {
        uint8_t byte_aux = rx_dma_buf[i];
        text[i] = ((byte_aux >= 0x20U) && (byte_aux < 0x7FU)) ? (char)byte_aux : '.';
    }
    text[size] = '\0';
    event_name(event_type, name, sizeof name);
    (void)snprintf(msg, sizeof msg, "[%s %2u bytes] '%s'\r\n",
                   name, (unsigned int)size, text);
    uart2_send_text(msg);
}

/* Traduce el codigo numerico del evento a texto legible ("IDLE", "TC" o "HT") */
static void event_name(uint32_t event_type, char *name, size_t name_size)
{
    switch (event_type) {
    case HAL_UART_RXEVENT_IDLE:
        (void)snprintf(name, name_size, "IDLE");
        break;
    case HAL_UART_RXEVENT_TC:
        (void)snprintf(name, name_size, "TC");
        break;
    case HAL_UART_RXEVENT_HT:
        (void)snprintf(name, name_size, "HT");
        break;
    default:
        (void)snprintf(name, name_size, "?");
        break;
    }
}