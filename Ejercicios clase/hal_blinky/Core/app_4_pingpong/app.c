/* app_4_pingpong/app.c - Etapa 4: recepcion ping-pong, transmision DMA, comandos */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "stm32f4xx_hal.h"
#include "app.h"
#include "system.h"
#include "cmd_parser.h"
#include "commands.h"
#include "pwm.h"

#define RX_BLOCK_SIZE  32U //pequeno a proposito: rafagas largas aun se parten en dos 
#define TX_BUF_SIZE     256U
#define LINE_MAX_LEN    63U // linea de comando mas larga, sin el '\0' 

typedef struct {
    uint8_t data[RX_BLOCK_SIZE];// el DMA escribe los bytes recibidos aqui 
    volatile uint16_t size;// bytes recibidos; valido cuando ready es true 
    volatile bool ready; //  true: el bloque pertenece a app_loop() 
} rx_block_t;

static rx_block_t rx_block[2]; //los dos bloques: A (0) y B (1) *
static volatile uint8_t rx_dma_index = 0U; // el bloque que el DMA esta llenando ahora 
static volatile bool rx_paused = false; //ambos bloques estaban ocupados: sin recepcion 
static volatile uint32_t rx_pause_count = 0U;


static UART_HandleTypeDef huart2;
static DMA_HandleTypeDef hdma_usart2_rx; //estatico: la HAL guarda un puntero a el
static volatile uint32_t rx_error_count = 0U;
static volatile uint32_t rx_last_error = 0U;
static DMA_HandleTypeDef hdma_usart2_tx;//static: la HAL guarda un puntero a el 
static uint8_t tx_fill[TX_BUF_SIZE];// app_loop() agrega texto aqui 
static uint16_t tx_fill_len = 0U;
static uint8_t tx_dma_buf[TX_BUF_SIZE]; //el DMA lee desde aqui mientras envia 
static volatile bool tx_busy = false;//true mientras el DMA esta enviando 
static char line[LINE_MAX_LEN + 1U];
static uint16_t line_len = 0U;
static bool line_too_long = false;

static void uart2_init(void);
static void uart2_start_rx(void);
static void uart2_send_text(const char *text);
static void uart2_send_bytes(const uint8_t *data, uint16_t length);
static void uart2_flush(void);
static void line_add_byte(uint8_t new_byte);
static void line_execute(void);

/* Se ejecuta una vez al inicio, despues del reloj y del heartbeat.
   Configura USART2 y su DMA, imprime el banner, inicia la primera recepcion. */
void app_init(void)
{
    uart2_init();
    pwm_init();//la salida PWM, en 0 %
    uart2_send_text("\r\nStage 4: ping-pong reception.\r\n> ");
    uart2_start_rx();
}

/* Se ejecuta por siempre, llamada desde main(). Usa el siguiente bloque una vez que el DMA
   lo ha terminado, lo devuelve, y reinicia la recepcion si estaba pausada. */
void app_loop(void)
{
    static uint8_t read_index = 0U;
    static uint32_t reported_errors = 0U;
    static uint32_t reported_pauses = 0U;
    char msg[64];

    /* 1. Usa el siguiente bloque, si el DMA lo ha terminado */
    if (rx_block[read_index].ready) {
        bool restart_aux;

        for (uint16_t i = 0U; i < rx_block[read_index].size; i++) {
            line_add_byte(rx_block[read_index].data[i]);
        }

        __disable_irq(); //devuelvo el bloque 
        rx_block[read_index].ready = false;
        restart_aux = rx_paused;
        rx_paused = false;
        __enable_irq();

        if (restart_aux) {
            rx_dma_index = read_index;// la recepcion esperaba por este bloque 
            uart2_start_rx();
        }
        read_index = (uint8_t)(1U - read_index); // los bloques se usan por turno: A, B, A... 
    }

    /* 2. Reporta lo que vieron las interrupciones */
    if (rx_error_count != reported_errors) {
        reported_errors = rx_error_count;
        (void)snprintf(msg, sizeof msg, "\r\n[uart error 0x%02lX, reception restarted]\r\n",(unsigned long)rx_last_error);
        uart2_send_text(msg);
    }
    if (rx_pause_count != reported_pauses) {
        reported_pauses = rx_pause_count;
        uart2_send_text("\r\n[reception paused: both blocks busy, data lost]\r\n");
    }

    /* 3. Envia por DMA el texto acumulado en tx_fill si el canal esta libre */
    uart2_flush();
}

/* ---- Lado de interrupciones ---- */

/* Manejador de interrupcion de USART2: la linea IDLE y los errores de recepcion llegan aqui. */
void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart2);
}

/* Manejador de interrupcion de DMA1 stream 5: "buffer lleno" (TC) y errores de DMA llegan aqui.
   Sin el, la HAL nunca se entera de que el DMA ha terminado. */
void DMA1_Stream5_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_rx);
}

/* Manejador de interrupcion del stream 6 de DMA1: el stream de TX reporta su progreso aqui. */
void DMA1_Stream6_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_tx);
}

/* Llamada por la HAL, dentro de una interrupcion, cuando el ultimo byte salio de USART2.
   Escribo mi propia version porque la HAL define esta funcion como __weak.
   Libera la transmision, para que uart2_flush() pueda enviar el siguiente texto. */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        tx_busy = false;
    }
}

/* Llamada por HAL_UART_Init() justo antes de escribir los registros del USART.
   Escribo mi propia version porque la HAL define esta funcion como __weak.
   Prepara todo alrededor de USART2: relojes, pines, flujo DMA y NVIC. */
void HAL_UART_MspInit(UART_HandleTypeDef *huart)
{
    GPIO_InitTypeDef gpio = {0};

    if (huart->Instance != USART2) {
        return;
    }

    /* 1. Relojes: USART2, sus pines (GPIOA) y el controlador DMA (DMA1) */
    __HAL_RCC_USART2_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();

    /* 2. Pines: PA2 = TX, PA3 = RX, ambos entregados a USART2 mediante AF7 */
    gpio.Pin       = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_PULLUP;
    gpio.Speed     = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &gpio);

    /* 3. DMA: stream 5, canal 4 es la linea de peticion de USART2_RX */
    hdma_usart2_rx.Instance                 = DMA1_Stream5;
    hdma_usart2_rx.Init.Channel             = DMA_CHANNEL_4;
    hdma_usart2_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY;
    hdma_usart2_rx.Init.PeriphInc           = DMA_PINC_DISABLE; // mismo registro de datos 
    hdma_usart2_rx.Init.MemInc              = DMA_MINC_ENABLE;  // siguiente posicion del buffer 
    hdma_usart2_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart2_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
    hdma_usart2_rx.Init.Mode                = DMA_NORMAL; // detenerse al llenarse 
    hdma_usart2_rx.Init.Priority            = DMA_PRIORITY_HIGH;
    hdma_usart2_rx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_usart2_rx) != HAL_OK) {
        Error_Handler();
    }
    __HAL_LINKDMA(huart, hdmarx, hdma_usart2_rx); // el handle UART ahora conoce su DMA 

    /* 3b. DMA para TX: stream 6, canal 4 es la linea de peticion de USART2_TX */
    hdma_usart2_tx.Instance                 = DMA1_Stream6;
    hdma_usart2_tx.Init.Channel             = DMA_CHANNEL_4;
    hdma_usart2_tx.Init.Direction           = DMA_MEMORY_TO_PERIPH;
    hdma_usart2_tx.Init.PeriphInc           = DMA_PINC_DISABLE; // mismo registro de datos 
    hdma_usart2_tx.Init.MemInc              = DMA_MINC_ENABLE;  //siguiente posicion del buffer 
    hdma_usart2_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart2_tx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
    hdma_usart2_tx.Init.Mode                = DMA_NORMAL;
    hdma_usart2_tx.Init.Priority            = DMA_PRIORITY_LOW;
    hdma_usart2_tx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_usart2_tx) != HAL_OK) {
        Error_Handler();
    }
    __HAL_LINKDMA(huart, hdmatx, hdma_usart2_tx);

    /* 4. NVIC: el flujo DMA (TC) y USART2 (IDLE, errores) */
    HAL_NVIC_SetPriority(DMA1_Stream5_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(DMA1_Stream5_IRQn);
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    HAL_NVIC_SetPriority(DMA1_Stream6_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(DMA1_Stream6_IRQn);
}

/* Llamada por la HAL, dentro de una interrupcion, cuando llega un bloque (IDLE o TC).
   Escribo mi propia version porque la HAL define esta funcion como __weak.
   Entrega el bloque lleno a app_loop() y recibe en el otro, si esta libre. */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if ((huart->Instance == USART2) &&
        (HAL_UARTEx_GetRxEventType(huart) != HAL_UART_RXEVENT_HT)) {
        uint8_t filled_index = rx_dma_index;
        uint8_t other_index = (uint8_t)(1U - filled_index);

        rx_block[filled_index].size = Size;
        rx_block[filled_index].ready = true; //de ahora en adelante app_loop() es su dueno 
        if (!rx_block[other_index].ready) {
            rx_dma_index = other_index; // el otro bloque esta libre: usalo 
            uart2_start_rx();
        } else {
            rx_paused = true;// ambos ocupados: app_loop() reinicia luego 
            rx_pause_count++;
        }
    }
}

/* Llamada por la HAL, dentro de una interrupcion, cuando USART2 o su DMA reporta un error.
   Escribo mi propia version porque la HAL define esta funcion como __weak.
   En modo DMA cada error detiene la recepcion, asi que registro el error y reinicio. */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        rx_last_error = HAL_UART_GetError(huart);
        rx_error_count++;
        if (huart->gState == HAL_UART_STATE_READY) {
            tx_busy = false; //un error de transmision tambien termina aqui
        }
        if (!rx_paused) {
            uart2_start_rx(); //cada error detiene la recepcion
        }
    }
}

/* ---- Funciones privadas ---- */

/* Lleno el handle de USART2 y llamo a HAL_UART_Init(). Los relojes, pines, DMA y NVIC
   ahora los configura HAL_UART_MspInit(), a la cual HAL_UART_Init() llama por si sola. */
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

/* Inicia una recepcion DMA hacia el bloque rx_dma_index, terminando en una linea IDLE o
   cuando el bloque este lleno. La HAL tambien activa HT; lo apago. */
static void uart2_start_rx(void){
    if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_block[rx_dma_index].data, RX_BLOCK_SIZE) == HAL_OK) {
        __HAL_DMA_DISABLE_IT(&hdma_usart2_rx, DMA_IT_HT);
    }
}

/* Agrega bytes al texto que espera ser enviado, y retorna de inmediato.
   Si no caben, se descarta el trozo completo: nada espera, nada se corta. */
static void uart2_send_bytes(const uint8_t *data, uint16_t length){
    if (length > (TX_BUF_SIZE - tx_fill_len)) {
        return;
    }
    memcpy(&tx_fill[tx_fill_len], data, length);
    tx_fill_len = (uint16_t)(tx_fill_len + length);
}

/* Agrega una cadena C al texto que espera ser enviado (ver uart2_send_bytes()). */
static void uart2_send_text(const char *text){
    uart2_send_bytes((const uint8_t *)text, (uint16_t)strlen(text));
}

/* Llamada al final de cada app_loop(). Si el DMA esta libre y hay texto esperando,
   lo copia a tx_dma_buf e inicia el DMA, para que app_loop() pueda seguir agregando texto. */
static void uart2_flush(void){
    if ((!tx_busy) && (tx_fill_len > 0U)) {
        memcpy(tx_dma_buf, tx_fill, tx_fill_len);
        tx_busy = true;// marcar primero: el callback puede ser rapido 
        if (HAL_UART_Transmit_DMA(&huart2, tx_dma_buf, tx_fill_len) == HAL_OK) {
            tx_fill_len = 0U;
        } else {
            tx_busy = false;// no inicio: reintentar la proxima vez 
        }
    }
}

/* Agrega un byte recibido a la linea que se esta escribiendo, y hace eco.
   Enter (\r, \n o \r\n) termina la linea y ejecuta line_execute(). */
static void line_add_byte(uint8_t new_byte)
{
    static uint8_t previous_byte = 0U;

    if ((new_byte == '\n') && (previous_byte == '\r')) {
        previous_byte = new_byte;
        return; //segunda mitad de "\r\n": ya manejada 
    }
    previous_byte = new_byte;

    if ((new_byte == '\r') || (new_byte == '\n')) { // fin de linea 
        uart2_send_text("\r\n");
        line_execute();
        uart2_send_text("> ");
    } else if (line_len < LINE_MAX_LEN) {
        line[line_len] = (char)new_byte;
        line_len++;
        uart2_send_bytes(&new_byte, 1U);// hacer eco: agregado al texto por enviar 
    } else {
        line_too_long = true; // seguir leyendo, pero rechazar la linea 
    }
}

/* Convierte la linea terminada en una cadena C, la analiza y ejecuta el comando,
   luego vacia la linea para la siguiente. Las lineas vacias se ignoran. */
static void line_execute(void)
{
    cmd_t cmd;
    char reply[96];

    if (line_too_long) {
        uart2_send_text("error: line too long\r\n");
    } else {
        line[line_len] = '\0'; // el contrato de cadena C */
        if (cmd_parse(line, &cmd)) { // false para una linea vacia 
            commands_execute(&cmd, reply, sizeof reply);
            uart2_send_text(reply);
            uart2_send_text("\r\n");
        }
    }
    line_len = 0U;
    line_too_long = false;
}

