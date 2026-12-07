/* ============================================================================
 * uart_comandos.c - Consola de comandos por USART2 usando DMA 
 *
 * Para que sirve este codigo (punto 3 del examen):
 *   Permite controlar todo el sistema escribiendo comandos desde el PC
 *   a 115200 baudios,8 bits, sin paridad, 1 bit de parada. Cada comando 
 *   termina con Enter.
 *
 * Hardware:
 *   - PA2 = USART2_TX y PA3 = USART2_RX (AF7). En la Nucleo-F411RE estos
 *     pines ya van al ST-LINK, asi que basta el cable USB: no hay cables extra.
 *
 * Como se usa el DMA:
 *   - RECEPCION: DMA1 Stream5 Canal4 en modo CIRCULAR. El DMA escribe cada
 *     byte que llega en rx_dma_buf[] sin usar el CPU. La funcion
 *     HAL_UARTEx_ReceiveToIdle_DMA() ademas genera un aviso cuando la linea
 *     queda en silencio (IDLE), cuando se llena la mitad y cuando se llena
 *     todo el buffer. En ese aviso (callback) se copian los bytes nuevos a la
 *     linea de comando hasta encontrar '\r' o '\n'.
 *   - TRANSMISION: DMA1 Stream6 Canal4 en modo NORMAL. uart_printf() arma el
 *     texto en tx_buf[] y el DMA lo envia solo; el CPU queda libre.
 *
 * Lista de comandos (17, contando help): ver la funcion cmd_help() o escribir "help".
 * ============================================================================ */

#include "uart_comandos.h"
#include "reloj_mco1.h"     /* Comandos mcoFuente, mcoDivisor, mcoEstado */
#include "reloj_rtc.h"      /* Comandos ponerHora, ponerFecha, leerHora, leerFecha */
#include "joystick_adc.h"   /* Comandos adcFrecuencia, adcCapturar, adcImprimir, joystick */
#include "led_rgb_pwm.h"    /* Comandos rgbFijo, rgbRespirar, rgbApagar, rgbEstado */
#include "app.h"            /* Comando oled (cambia la pantalla) */

#include <stdio.h>          /* vsnprintf, sscanf */
#include <stdarg.h>         /* va_list para uart_printf */
#include <string.h>         /* memcpy, strlen */
#include <strings.h>        /* strcasecmp: compara sin importar mayusculas */

/* ---------------------- Manejadores globales ---------------------- */
UART_HandleTypeDef huart2         = {0};   /* USART2 */
DMA_HandleTypeDef  hdma_usart2_rx = {0};   /* DMA1 Stream5: recepcion */
DMA_HandleTypeDef  hdma_usart2_tx = {0};   /* DMA1 Stream6: transmision */

/* ---------------------- Buffers ---------------------- */
static uint8_t rx_dma_buf[UART_RX_DMA_TAM];   /* Aqui escribe el DMA de recepcion */
static uint16_t rx_pos_anterior = 0U;         /* Hasta donde ya se proceso rx_dma_buf */

static char linea_rx[UART_LINEA_TAM];         /* Comando que se esta armando letra por letra */
static uint8_t linea_len = 0U;                /* Cuantas letras lleva linea_rx */

static char comando[UART_LINEA_TAM];          /* Comando completo listo para ejecutar */
static volatile uint8_t comando_listo = 0U;   /* 1 = hay un comando esperando en comando[] */

static char tx_buf[UART_TX_TAM];              /* Aqui se arma el texto que envia el DMA */
static volatile uint8_t tx_ocupado = 0U;      /* 1 = el DMA de transmision esta enviando */

/* =========================================================================
 * Configuracion del hardware
 * ========================================================================= */
static void uart_gpio_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();            /* Reloj del puerto A */

    gpio.Pin       = GPIO_PIN_2 | GPIO_PIN_3;/* PA2 = TX, PA3 = RX */
    gpio.Mode      = GPIO_MODE_AF_PP;        /* Funcion alterna push-pull */
    gpio.Pull      = GPIO_PULLUP;            /* La linea UART en reposo esta en 1 */
    gpio.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF7_USART2;        /* AF7 conecta el pin al USART2 */
    HAL_GPIO_Init(GPIOA, &gpio);
}

static void uart_dma_init(void)
{
    __HAL_RCC_DMA1_CLK_ENABLE();             /* Reloj del DMA1 */

    /* --- Recepcion: DMA1 Stream5 Canal4 = USART2_RX (tabla 28 del RM0383) --- */
    hdma_usart2_rx.Instance                 = DMA1_Stream5;
    hdma_usart2_rx.Init.Channel             = DMA_CHANNEL_4;
    hdma_usart2_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY;  /* USART2->DR -> RAM */
    hdma_usart2_rx.Init.PeriphInc           = DMA_PINC_DISABLE;      /* Siempre el mismo registro DR */
    hdma_usart2_rx.Init.MemInc              = DMA_MINC_ENABLE;       /* Avanza en rx_dma_buf */
    hdma_usart2_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;   /* Datos de 8 bits */
    hdma_usart2_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
    hdma_usart2_rx.Init.Mode                = DMA_CIRCULAR;          /* Nunca se detiene */
    hdma_usart2_rx.Init.Priority            = DMA_PRIORITY_MEDIUM;
    hdma_usart2_rx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    HAL_DMA_Init(&hdma_usart2_rx);
    __HAL_LINKDMA(&huart2, hdmarx, hdma_usart2_rx);                  /* Enlaza DMA <-> UART */

    /* --- Transmision: DMA1 Stream6 Canal4 = USART2_TX --- */
    hdma_usart2_tx.Instance                 = DMA1_Stream6;
    hdma_usart2_tx.Init.Channel             = DMA_CHANNEL_4;
    hdma_usart2_tx.Init.Direction           = DMA_MEMORY_TO_PERIPH;  /* RAM -> USART2->DR */
    hdma_usart2_tx.Init.PeriphInc           = DMA_PINC_DISABLE;
    hdma_usart2_tx.Init.MemInc              = DMA_MINC_ENABLE;       /* Avanza en tx_buf */
    hdma_usart2_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    hdma_usart2_tx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
    hdma_usart2_tx.Init.Mode                = DMA_NORMAL;            /* Envia una vez y se detiene */
    hdma_usart2_tx.Init.Priority            = DMA_PRIORITY_LOW;
    hdma_usart2_tx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    HAL_DMA_Init(&hdma_usart2_tx);
    __HAL_LINKDMA(&huart2, hdmatx, hdma_usart2_tx);

    /* Interrupciones de los dos streams */
    HAL_NVIC_SetPriority(DMA1_Stream5_IRQn, 5U, 0U);
    HAL_NVIC_EnableIRQ(DMA1_Stream5_IRQn);
    HAL_NVIC_SetPriority(DMA1_Stream6_IRQn, 5U, 0U);
    HAL_NVIC_EnableIRQ(DMA1_Stream6_IRQn);
}

/* Arranca (o re-arranca) la recepcion circular con deteccion de linea en silencio */
static void uart_iniciar_recepcion(void)
{
    rx_pos_anterior = 0U;
    HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_dma_buf, UART_RX_DMA_TAM);
}

void uart_comandos_init(void)
{
    uart_gpio_init();
    uart_dma_init();

    __HAL_RCC_USART2_CLK_ENABLE();            /* Reloj del USART2 (bus APB1 = 50 MHz) */

    huart2.Instance          = USART2;
    huart2.Init.BaudRate     = UART_BAUDIOS;          /* 115200 baudios */
    huart2.Init.WordLength   = UART_WORDLENGTH_8B;    /* 8 bits de datos */
    huart2.Init.StopBits     = UART_STOPBITS_1;       /* 1 bit de parada */
    huart2.Init.Parity       = UART_PARITY_NONE;      /* Sin paridad */
    huart2.Init.Mode         = UART_MODE_TX_RX;       /* Transmite y recibe */
    huart2.Init.HwFlowCtl    = UART_HWCONTROL_NONE;   /* Sin RTS/CTS */
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;
    HAL_UART_Init(&huart2);

    /* La interrupcion del USART2 detecta IDLE, fin de transmision y errores */
    HAL_NVIC_SetPriority(USART2_IRQn, 5U, 0U);
    HAL_NVIC_EnableIRQ(USART2_IRQn);

    uart_iniciar_recepcion();

    uart_printf("\r\n=== Examen Taller V - Nucleo-F411RE a 100 MHz ===\r\n");
    uart_printf("Escriba 'help' para ver los comandos\r\n> ");
}

/* =========================================================================
 * Transmision con DMA
 * ========================================================================= */
void uart_printf(const char *formato, ...)
{
    va_list args;
    int largo;
    uint32_t inicio = HAL_GetTick();

    /* Espera a que el DMA termine el mensaje anterior (maximo 200 ms) */
    while ((tx_ocupado != 0U) && ((HAL_GetTick() - inicio) < 200U))
    {
    }

    /* Arma el texto con formato dentro de tx_buf (como printf) */
    va_start(args, formato);
    largo = vsnprintf(tx_buf, sizeof(tx_buf), formato, args);
    va_end(args);

    if (largo <= 0)
    {
        return;                               /* Nada que enviar */
    }
    if (largo >= (int)sizeof(tx_buf))
    {
        largo = (int)sizeof(tx_buf) - 1;      /* El texto se recorto al tamano del buffer */
    }

    tx_ocupado = 1U;                          /* Marca el DMA como ocupado */
    if (HAL_UART_Transmit_DMA(&huart2, (uint8_t *)tx_buf, (uint16_t)largo) != HAL_OK)
    {
        tx_ocupado = 0U;                      /* No arranco: libera la bandera */
    }
}

/* HAL avisa que el DMA termino de enviar todo el mensaje */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2)
    {
        tx_ocupado = 0U;
    }
}

/* =========================================================================
 * Recepcion con DMA
 * ========================================================================= */

/* Agrega una letra a la linea; con Enter ('\r' o '\n') la marca como comando completo */
static void uart_procesar_byte(uint8_t c)
{
    if ((c == '\r') || (c == '\n'))
    {
        if ((linea_len > 0U) && (comando_listo == 0U))
        {
            linea_rx[linea_len] = '\0';                     /* Termina el texto */
            memcpy(comando, linea_rx, (size_t)linea_len + 1U); /* Lo pasa a 'comando' */
            comando_listo = 1U;                             /* Avisa al app_loop */
        }
        linea_len = 0U;                                     /* Empieza una linea nueva */
    }
    else if ((c == 0x08U) || (c == 0x7FU))                  /* Tecla borrar */
    {
        if (linea_len > 0U)
        {
            linea_len--;
        }
    }
    else if (linea_len < (UART_LINEA_TAM - 1U))
    {
        linea_rx[linea_len++] = (char)c;                    /* Guarda la letra */
    }
}

/* HAL llama esta funcion cuando la linea queda en silencio (IDLE), o cuando el
 * DMA llena la mitad o todo rx_dma_buf. 'posicion' indica hasta donde escribio el DMA. */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t posicion)
{
    uint16_t fin;

    if (huart->Instance != USART2)
    {
        return;
    }

    /* Cuando el DMA llena todo el buffer, HAL entrega posicion = UART_RX_DMA_TAM (64).
     * Como el indice da la vuelta a 0 al llegar a 64, nunca seria igual a 64 y el
     * while quedaria en un bucle infinito DENTRO de la interrupcion (se congelaba
     * todo, incluso el LED de estado). Por eso 64 se convierte en 0 ANTES del bucle. */
    fin = (posicion >= UART_RX_DMA_TAM) ? 0U : posicion;

    /* Procesa solo los bytes nuevos: desde rx_pos_anterior hasta 'fin' */
    while (rx_pos_anterior != fin)
    {
        uart_procesar_byte(rx_dma_buf[rx_pos_anterior]);
        rx_pos_anterior++;
        if (rx_pos_anterior >= UART_RX_DMA_TAM)
        {
            rx_pos_anterior = 0U;             /* El buffer es circular: vuelve al inicio */
        }
    }
}

/* Si hay un error (ruido, sobre-escritura), HAL detiene la recepcion: la reiniciamos */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2)
    {
        uart_iniciar_recepcion();
    }
}

/* =========================================================================
 * Comandos
 * ========================================================================= */
static void cmd_help(void)
{
    uart_printf("\r\n------------------- COMANDOS -------------------\r\n");
    uart_printf(" help                        Muestra esta ayuda\r\n");
    uart_printf("--- MCO1 (PA8) ---\r\n");
    uart_printf(" mcoFuente <hsi|lse|pll>     Senal que sale por PA8\r\n");
    uart_printf(" mcoDivisor <1..5>           Divisor de la senal de PA8\r\n");
    uart_printf(" mcoEstado                   Configuracion actual del MCO1\r\n");
    uart_printf("--- RTC ---\r\n");
    uart_printf(" ponerHora <hh> <mm> <ss>    Ajusta la hora (24 h)\r\n");
    uart_printf(" ponerFecha <dd> <mm> <aa>   Ajusta la fecha (aa = 00..99)\r\n");
    uart_printf(" leerHora                    Lee la hora\r\n");
    uart_printf(" leerFecha                   Lee la fecha\r\n");
    uart_printf("--- Joystick (ADC) ---\r\n");
    uart_printf(" adcFrecuencia <Hz>          Frecuencia de muestreo (100..100000)\r\n");
    uart_printf(" adcCapturar                 Captura 512 muestras por canal\r\n");
    uart_printf(" adcImprimir                 Imprime la captura (n, X, Y)\r\n");
    uart_printf(" joystick                    Valor actual de X, Y\r\n");
    uart_printf("--- LED RGB (anodo comun) ---\r\n");
    uart_printf(" rgbFijo <r> <g> <b>         Brillo fijo en %% (0..100)\r\n");
    uart_printf(" rgbRespirar <r> <g> <b>     Respiracion con DMA (1 = activo)\r\n");
    uart_printf(" rgbApagar                   Apaga el LED RGB\r\n");
    uart_printf(" rgbEstado                   Estado actual del LED RGB\r\n");
    uart_printf("--- OLED ---\r\n");
    uart_printf(" oled <1|2|3>                1 = joystick, 2 = fecha, 3 = RGB\r\n");
    uart_printf("------------------------------------------------\r\n");
}

/* Nombre de la fuente del MCO1 para imprimir */
static const char *nombre_fuente(mco1_fuente_t f)
{
    switch (f)
    {
        case MCO1_FUENTE_HSI: return "HSI (16 MHz)";
        case MCO1_FUENTE_LSE: return "LSE (32.768 kHz)";
        default:              return "PLL (100 MHz)";
    }
}

static void cmd_mco_info(void)
{
    uart_printf("MCO1 (PA8): %s / %u\r\n",
                nombre_fuente(reloj_mco1_get_fuente()),
                (unsigned int)reloj_mco1_get_prescaler());
}

static void cmd_get_time(void)
{
    rtc_fecha_hora_t t;
    if (rtc_reloj_get(&t) != 0U)
    {
        uart_printf("Hora: %02u:%02u:%02u\r\n", t.horas, t.minutos, t.segundos);
    }
    else
    {
        uart_printf("Error: el RTC no responde por I2C\r\n");
    }
}

static void cmd_get_date(void)
{
    rtc_fecha_hora_t t;
    if (rtc_reloj_get(&t) != 0U)
    {
        uart_printf("Fecha: %02u/%02u/20%02u\r\n", t.dia, t.mes, t.anio);
    }
    else
    {
        uart_printf("Error: el RTC no responde por I2C\r\n");
    }
}

/* Espera a que termine la captura del ADC (como maximo 2 s) */
static uint8_t esperar_captura(void)
{
    uint32_t inicio = HAL_GetTick();
    while (joystick_captura_lista() == 0U)
    {
        if ((HAL_GetTick() - inicio) > 2000U)
        {
            return 0U;
        }
    }
    return 1U;
}

static void cmd_adc_print(void)
{
    if (joystick_captura_lista() == 0U)
    {
        uart_printf("Primero ejecute adcCapturar\r\n");
        return;
    }
    uart_printf("# fs = %lu Hz, %u muestras por canal\r\n",
                (unsigned long)joystick_get_frecuencia(), (unsigned int)JOY_NUM_MUESTRAS);
    uart_printf("n\tX\tY\r\n");
    for (uint32_t n = 0U; n < JOY_NUM_MUESTRAS; n++)
    {
        /* Cada linea se envia por DMA; uart_printf espera a que termine la anterior */
        uart_printf("%lu\t%u\t%u\r\n", (unsigned long)n,
                    (unsigned int)joy_x_datos[n], (unsigned int)joy_y_datos[n]);
    }
    uart_printf("# fin\r\n");
}

static void cmd_rgb_info(void)
{
    led_rgb_estado_t e = led_rgb_get_estado();
    uart_printf("RGB modo %s: R=%u%% G=%u%% B=%u%%\r\n",
                (e.modo == LED_RGB_MODO_RESPIRACION) ? "respiracion" : "fijo",
                e.r, e.g, e.b);
}

/* Interpreta el texto recibido y ejecuta el comando correspondiente */
static void uart_ejecutar(const char *texto)
{
    char nombre[16] = {0};    /* Primera palabra: nombre del comando */
    char arg_txt[16] = {0};   /* Segunda palabra (cuando es texto, ej. "pll") */
    unsigned int a = 0U, b = 0U, c = 0U; /* Hasta 3 argumentos numericos */
    unsigned long valor = 0UL;           /* Argumento numerico grande (frecuencia) */
    int n_args;

    /* Separa la primera palabra (el comando) */
    if (sscanf(texto, "%15s", nombre) != 1)
    {
        return;
    }

    if (strcasecmp(nombre, "help") == 0)
    {
        cmd_help();
    }
    /* -------------------- MCO1 -------------------- */
    else if (strcasecmp(nombre, "mcoFuente") == 0)
    {
        if (sscanf(texto, "%*s %15s", arg_txt) == 1)
        {
            if      (strcasecmp(arg_txt, "hsi") == 0) { reloj_mco1_set_fuente(MCO1_FUENTE_HSI); }
            else if (strcasecmp(arg_txt, "lse") == 0) { reloj_mco1_set_fuente(MCO1_FUENTE_LSE); }
            else if (strcasecmp(arg_txt, "pll") == 0) { reloj_mco1_set_fuente(MCO1_FUENTE_PLL); }
            else { uart_printf("Uso: mcoFuente <hsi|lse|pll>\r\n"); return; }
            cmd_mco_info();
        }
        else
        {
            uart_printf("Uso: mcoFuente <hsi|lse|pll>\r\n");
        }
    }
    else if (strcasecmp(nombre, "mcoDivisor") == 0)
    {
        if ((sscanf(texto, "%*s %u", &a) == 1) && (a >= 1U) && (a <= 5U))
        {
            reloj_mco1_set_prescaler((uint8_t)a);
            cmd_mco_info();
        }
        else
        {
            uart_printf("Uso: mcoDivisor <1..5>\r\n");
        }
    }
    else if (strcasecmp(nombre, "mcoEstado") == 0)
    {
        cmd_mco_info();
    }
    /* -------------------- RTC -------------------- */
    else if (strcasecmp(nombre, "ponerHora") == 0)
    {
        n_args = sscanf(texto, "%*s %u %u %u", &a, &b, &c);
        if ((n_args == 3) && (rtc_reloj_set_hora((uint8_t)a, (uint8_t)b, (uint8_t)c) != 0U))
        {
            cmd_get_time();       /* Lee de vuelta para verificar que quedo bien */
        }
        else
        {
            uart_printf("Uso: ponerHora <hh 0-23> <mm 0-59> <ss 0-59>\r\n");
        }
    }
    else if (strcasecmp(nombre, "ponerFecha") == 0)
    {
        n_args = sscanf(texto, "%*s %u %u %u", &a, &b, &c);
        if ((n_args == 3) && (rtc_reloj_set_fecha((uint8_t)a, (uint8_t)b, (uint8_t)c) != 0U))
        {
            cmd_get_date();
        }
        else
        {
            uart_printf("Uso: ponerFecha <dd 1-31> <mm 1-12> <aa 0-99>\r\n");
        }
    }
    else if (strcasecmp(nombre, "leerHora") == 0)
    {
        cmd_get_time();
    }
    else if (strcasecmp(nombre, "leerFecha") == 0)
    {
        cmd_get_date();
    }
    /* -------------------- ADC / Joystick -------------------- */
    else if (strcasecmp(nombre, "adcFrecuencia") == 0)
    {
        if ((sscanf(texto, "%*s %lu", &valor) == 1) && (joystick_set_frecuencia((uint32_t)valor) != 0U))
        {
            uart_printf("Frecuencia de muestreo = %lu Hz\r\n", (unsigned long)joystick_get_frecuencia());
        }
        else
        {
            uart_printf("Uso: adcFrecuencia <%lu..%lu Hz>\r\n",
                        (unsigned long)JOY_FS_MIN_HZ, (unsigned long)JOY_FS_MAX_HZ);
        }
    }
    else if (strcasecmp(nombre, "adcCapturar") == 0)
    {
        joystick_pedir_captura();
        if (esperar_captura() != 0U)
        {
            uart_printf("Captura lista: %u muestras por canal a %lu Hz\r\n",
                        (unsigned int)JOY_NUM_MUESTRAS, (unsigned long)joystick_get_frecuencia());
        }
        else
        {
            uart_printf("Error: la captura no termino\r\n");
        }
    }
    else if (strcasecmp(nombre, "adcImprimir") == 0)
    {
        cmd_adc_print();
    }
    else if (strcasecmp(nombre, "joystick") == 0)
    {
        uart_printf("X = %u  Y = %u\r\n", joystick_get_x(), joystick_get_y());
    }
    /* -------------------- LED RGB -------------------- */
    else if (strcasecmp(nombre, "rgbFijo") == 0)
    {
        n_args = sscanf(texto, "%*s %u %u %u", &a, &b, &c);
        if ((n_args == 3) && (a <= 100U) && (b <= 100U) && (c <= 100U))
        {
            led_rgb_set_color((uint8_t)a, (uint8_t)b, (uint8_t)c);
            cmd_rgb_info();
        }
        else
        {
            uart_printf("Uso: rgbFijo <r> <g> <b>   (0..100 %%)\r\n");
        }
    }
    else if (strcasecmp(nombre, "rgbRespirar") == 0)
    {
        n_args = sscanf(texto, "%*s %u %u %u", &a, &b, &c);
        if ((n_args == 3) && (a <= 1U) && (b <= 1U) && (c <= 1U))
        {
            led_rgb_respirar((uint8_t)a, (uint8_t)b, (uint8_t)c);
            cmd_rgb_info();
        }
        else
        {
            uart_printf("Uso: rgbRespirar <r> <g> <b>   (0 o 1)\r\n");
        }
    }
    else if (strcasecmp(nombre, "rgbApagar") == 0)
    {
        led_rgb_apagar();
        cmd_rgb_info();
    }
    else if (strcasecmp(nombre, "rgbEstado") == 0)
    {
        cmd_rgb_info();
    }
    /* -------------------- OLED -------------------- */
    else if (strcasecmp(nombre, "oled") == 0)
    {
        if ((sscanf(texto, "%*s %u", &a) == 1) && (a >= 1U) && (a <= 3U))
        {
            app_set_pantalla((uint8_t)(a - 1U));  /* 1..3 del usuario -> 0..2 interno */
            uart_printf("Pantalla OLED %u\r\n", a);
        }
        else
        {
            uart_printf("Uso: oled <1|2|3>\r\n");
        }
    }
    else
    {
        uart_printf("Comando desconocido: '%s'. Escriba help\r\n", nombre);
    }
}

/* Se llama en cada vuelta de app_loop(): si hay comando, lo ejecuta */
void uart_comandos_loop(void)
{
    if (comando_listo != 0U)
    {
        uart_ejecutar(comando);
        comando_listo = 0U;           /* Libera el espacio para el siguiente comando */
        uart_printf("> ");            /* Indicador de que puede escribir otro comando */
    }
}
