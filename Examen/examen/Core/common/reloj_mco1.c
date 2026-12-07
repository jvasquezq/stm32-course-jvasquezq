/* ============================================================================
 * reloj_mco1.c - Reloj principal a 100 MHz y control dinamico de MCO1 (PA8)
 *
 * Que se hace en este codigo:
 *   - Acelera el CPU (SYSCLK) a 100 MHz usando HSI + PLL.
 *   - Enciende HSI (16 MHz), LSE (32.768 kHz) y PLL (100 MHz).
 *   - Permite cambiar en tiempo real (desde UART) la fuente y el prescaler
 *     que salen fisicamente por el pin PA8 hacia el osciloscopio.
 * ============================================================================ */

#include "reloj_mco1.h"

/* Variables internas ('static' = privadas de este archivo) que recuerdan
 * cual fuente y cual divisor estan activos actualmente en PA8.
 * Asi podemos cambiar uno sin borrar la configuracion del otro. */
static uint32_t fuente_actual    = RCC_MCO1SOURCE_PLLCLK;
static uint32_t prescaler_actual = RCC_MCODIV_5;

/* Copias "legibles" de la configuracion, para poder mostrarlas por UART (comando mcoEstado) */
static mco1_fuente_t fuente_legible   = MCO1_FUENTE_PLL; /* Fuente actual como enumeracion */
static uint8_t divisor_legible  = 5U; /* Divisor actual como numero (1 a 5) */

/* Configura el pin fisico PA8 para que saque la señal del multiplexor MCO1 */
static void mco1_gpio_init(void)
{
    /* Estructura con los parametros electricos del pin, limpia en ceros */
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    /* 1. Enciende la alimentacion de reloj del puerto GPIOA (donde esta PA8) */
    __HAL_RCC_GPIOA_CLK_ENABLE();

    /* 2. Configura las caracteristicas del pin PA8: */
    GPIO_InitStruct.Pin       = GPIO_PIN_8;/* Selecciona el pin 8 */
    GPIO_InitStruct.Mode      = GPIO_MODE_AF_PP;/* Funcion Alternativa Push-Pull: el hardware de reloj controla el pin */
    GPIO_InitStruct.Pull      = GPIO_NOPULL;/* Sin resistencias internas (es una salida digital activa) */
    GPIO_InitStruct.Speed     = GPIO_SPEED_FREQ_VERY_HIGH; /* Velocidad maxima para que senales de hasta 20-100 MHz no se deformen */
    GPIO_InitStruct.Alternate = GPIO_AF0_MCO;/* Conecta internamente PA8 al canal de salida MCO1 (AF0) */

    /* 3. Aplica fisicamente la configuracion sobre el puerto A */
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
}

/* Funcion principal de arranque: configura los 100 MHz y deja MCO1 activo */
void reloj_mco1_init(void)
{
    /* Estructuras para configurar los osciladores y los divisores de los buses */
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    /* 1. Enciende el reloj del modulo de energia (PWR) para controlar voltajes internos */
    __HAL_RCC_PWR_CLK_ENABLE();

    /* 2. Pone el regulador interno en Escala 1: voltaje necesario para soportar 100 MHz */
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

    /* 3. Desbloquea el dominio de respaldo (Backup Domain): obligatorio en STM32
     *    antes de encender el cristal externo de baja frecuencia LSE (32.768 kHz) */
    HAL_PWR_EnableBkUpAccess();

    /* 4. Configura los 3 relojes base: HSI (16 MHz), LSE (32.768 kHz) y PLL (100 MHz).
     *    Formula PLL: ((16 MHz / PLLM=8) * PLLN=100) / PLLP=2 = 100 MHz */
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI | RCC_OSCILLATORTYPE_LSE; /* Selecciona HSI y LSE para configurarlos */
    RCC_OscInitStruct.HSIState = RCC_HSI_ON;                 /* Enciende oscilador interno de 16 MHz */
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT; /* Usa ajuste de fabrica de 16 MHz */
    RCC_OscInitStruct.LSEState = RCC_LSE_ON; /* Enciende cristal externo de 32.768 kHz (PC14/PC15) */
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;  /* Enciende el multiplicador PLL */
    RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI; /* Alimenta el PLL usando el HSI de 16 MHz */
    RCC_OscInitStruct.PLL.PLLM = 8U; /* Divide 16 MHz / 8 = 2 MHz a la entrada del PLL */
    RCC_OscInitStruct.PLL.PLLN = 100U;  /* Multiplica 2 MHz * 100 = 200 MHz internos */
    RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;  /* Divide 200 MHz / 2 = 100 MHz para la CPU */
    RCC_OscInitStruct.PLL.PLLQ = 4U;  /* Divide 200 MHz / 4 = 50 MHz para perifericos USB/SDIO */

    /* Ejecuta el arranque de HSI, LSE y PLL; si alguno falla, detiene el programa aqui */
    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
    {
        while (1) { }
    }

    /* 5. Distribuye los 100 MHz a la CPU y a los buses de perifericos: */
    RCC_ClkInitStruct.ClockType      = RCC_CLOCKTYPE_HCLK  | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK; /* El procesador toma su reloj del PLL (100 MHz) */
    RCC_ClkInitStruct.AHBCLKDivider  = RCC_SYSCLK_DIV1;         /* Bus principal AHB a 100 MHz (100 / 1) */
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;           /* Bus lento APB1 a 50 MHz (100 / 2, limite del chip) */
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;           /* Bus rapido APB2 a 100 MHz (100 / 1) */

    /* Aplica los relojes de bus con 3 ciclos de espera (FLASH_LATENCY_3) para que
     * la memoria Flash pueda leerse sin errores a 100 MHz */
    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_3) != HAL_OK)
    {
        while (1) { }
    }

    /* 6. Prepara el pin PA8 y saca por defecto PLL / 5 = 20 MHz (100 MHz) */
    mco1_gpio_init();
    fuente_actual= RCC_MCO1SOURCE_PLLCLK;
    prescaler_actual = RCC_MCODIV_5;
    HAL_RCC_MCOConfig(RCC_MCO1, fuente_actual, prescaler_actual);
}

/* Cambia la señal de entrada del multiplexor MCO1 (llamada desde comandos UART) */
void reloj_mco1_set_fuente(mco1_fuente_t fuente)
{
    /* Traduce nuestra enumeracion limpia a las constantes de registro de HAL */
    switch (fuente)
    {
        case MCO1_FUENTE_HSI:
            fuente_actual = RCC_MCO1SOURCE_HSI;    /* Selecciona 16 MHz */
            break;
        case MCO1_FUENTE_LSE:
            fuente_actual = RCC_MCO1SOURCE_LSE;    /* Selecciona 32.768 kHz */
            break;
        case MCO1_FUENTE_PLL:
        default:
            fuente_actual = RCC_MCO1SOURCE_PLLCLK; /* Selecciona 100 MHz */
            break;
    }

    /* Recuerda la fuente elegida (si llego un valor invalido, quedo PLL) */
    fuente_legible = (fuente <= MCO1_FUENTE_PLL) ? fuente : MCO1_FUENTE_PLL;

    /* Reprograma el registro RCC->CFGR con la nueva fuente manteniendo el prescaler actual */
    HAL_RCC_MCOConfig(RCC_MCO1, fuente_actual, prescaler_actual);
}

/* Cambia el divisor de frecuencia del multiplexor MCO1 (llamada desde comandos UART) */
void reloj_mco1_set_prescaler(uint8_t div)
{
    /* Traduce el numero entero (1 a 5) a la mascara de bits correspondiente de HAL */
    switch (div)
    {
        case 1U: prescaler_actual = RCC_MCODIV_1; break; /* Divide entre 1 (frecuencia directa) */
        case 2U: prescaler_actual = RCC_MCODIV_2; break; /* Divide entre 2 */
        case 3U: prescaler_actual = RCC_MCODIV_3; break; /* Divide entre 3 */
        case 4U: prescaler_actual = RCC_MCODIV_4; break; /* Divide entre 4 */
        case 5U:
        default: prescaler_actual = RCC_MCODIV_5; break; /* Divide entre 5 */
    }

    /* Recuerda el divisor elegido (si llego un valor invalido, quedo 5) */
    divisor_legible = ((div >= 1U) && (div <= 5U)) ? div : 5U;

    /* Reprograma el registro RCC->CFGR con el nuevo divisor manteniendo la fuente actual */
    HAL_RCC_MCOConfig(RCC_MCO1, fuente_actual, prescaler_actual);
}

/* Devuelve la fuente que sale actualmente por PA8 */
mco1_fuente_t reloj_mco1_get_fuente(void)
{
    return fuente_legible;
}

/* Devuelve el divisor (1 a 5) que se aplica actualmente a la senal de PA8 */
uint8_t reloj_mco1_get_prescaler(void)
{
    return divisor_legible;
}
