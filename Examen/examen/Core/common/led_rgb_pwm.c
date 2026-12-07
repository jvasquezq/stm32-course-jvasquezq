/* ============================================================================
 * led_rgb_pwm.c - LED RGB controlado con PWM (TIM3) + DMA (efecto respiracion)
 *
 * Para que sirve este codigo:
 *   Controla el brillo de cada color del LED RGB variando el ciclo util de una
 *   senal PWM. Tiene dos modos de funcionamiento que se eligen por UART:
 *     1. MODO FIJO: cada color queda con un brillo fijo de 0 a 100 %.
 *        (comando:  rgbFijo R G B)
 *     2. MODO RESPIRACION: el DMA copia automaticamente una tabla senoidal a
 *        los registros CCR1, CCR2 y CCR4 en cada desborde del TIM3, sin usar
 *        el CPU. Se elige cuales colores respiran.
 *        (comando:  rgbRespirar R G B   con R, G, B = 0 o 1)
 *
 * Hardware y conexiones (todos los pines van al TIM3 con funcion alterna AF2):
 *   - PA6 -> R (TIM3_CH1)
 *   - PA7 -> G (TIM3_CH2)
 *   - PB1 -> B (TIM3_CH4)
 *
 * Calculo de la frecuencia PWM:
 *   - TIM3 esta en APB1 (50 MHz), pero el reloj del timer es x2 = 100 MHz.
 *   - Prescaler 99  -> 100 MHz / 100 = 1 MHz (cada conteo dura 1 us)
 *   - Periodo  999  -> 1000 conteos = 1 ms  -> PWM de 1 kHz
 *   - Respiracion: 2000 pasos de tabla * 1 ms = 2 s por ciclo de respiracion.
 * ============================================================================ */

#include "led_rgb_pwm.h"        /* Declaraciones y constantes del driver RGB */
#include "stm32f4xx_hal.h"      /* Funciones HAL y registros del STM32F4 */
#include <math.h>               /* sinf() para construir la tabla de respiracion */

/* En cada evento de update el DMA escribe 4 palabras: CCR1, CCR2, CCR3, CCR4 */
#define LED_RGB_DMA_BURST_CHANNELS  4U

/* Tabla de media onda senoidal (0 -> maximo -> 0) escalada al periodo del PWM */
static uint32_t breathTable[LED_RGB_BREATH_TABLE_SIZE];

/* Tabla que lee el DMA: por cada paso hay 4 valores seguidos (CCR1..CCR4).
 * Debe ser 'static' (vive todo el programa) porque el DMA guarda su direccion. */
static uint32_t breathBurstTable[LED_RGB_BREATH_TABLE_SIZE * LED_RGB_DMA_BURST_CHANNELS];

/* Manejador privado con la configuracion y estado del TIM3 */
static TIM_HandleTypeDef htim3_rgb;

/* Manejador global del DMA (sin static): stm32f4xx_it.c lo usa en DMA1_Stream2_IRQHandler */
DMA_HandleTypeDef hdma_tim3_up = {0};

/* Estado actual del LED (se guarda para mostrarlo en la OLED y por UART) */
static led_rgb_estado_t estado_rgb = {0};

/* Llena la tabla con media onda senoidal (angulo de 0 a pi) escalada al periodo */
static void BuildBreathTable(void)
{
    for (uint32_t i = 0U; i < LED_RGB_BREATH_TABLE_SIZE; i++)
    {
        /* Angulo que avanza de 0 a pi a lo largo de la tabla */
        float angle = ((float)i / (float)(LED_RGB_BREATH_TABLE_SIZE - 1U)) * 3.14159f;
        /* sin(angulo) va de 0 a 1 y vuelve a 0; se multiplica por el periodo (999) */
        breathTable[i] = (uint32_t)(sinf(angle) * (float)LED_RGB_PWM_PERIOD);
    }
}

/* Ajusta un valor de CCR segun el tipo de LED (LED_RGB_ANODO_COMUN en led_rgb_pwm.h).
 * 'brillo' va de 0 (apagado) a LED_RGB_PWM_PERIOD + 1 (encendido todo el tiempo).
 *  - Anodo comun:  el color se enciende cuando el pin esta en 0 V   -> CCR = 1000 - brillo.
 *    (Con CCR = 1000 > ARR = 999 la salida queda siempre en 3.3 V = LED apagado.)
 *  - Catodo comun: el color se enciende cuando el pin esta en 3.3 V -> CCR = brillo. */
static uint32_t aplicar_polaridad(uint32_t brillo)
{
#if LED_RGB_ANODO_COMUN
    return (LED_RGB_PWM_PERIOD + 1U) - brillo;
#else
    return brillo;
#endif
}

/* Convierte un porcentaje (0-100) en el valor de comparacion del PWM */
static uint32_t porcentaje_a_ccr(uint8_t porcentaje)
{
    if (porcentaje > 100U)          /* Recorta valores fuera de rango */
    {
        porcentaje = 100U;
    }
    /* Regla de tres: 0 % -> 0, 100 % -> 1000; luego se ajusta al tipo de LED */
    return aplicar_polaridad(((uint32_t)porcentaje * (LED_RGB_PWM_PERIOD + 1U)) / 100U);
}

/* Prepara la tabla del DMA eligiendo que colores respiran (1) y cuales quedan en 0 */
static void led_rgb_set_breath_colors(uint8_t rojo, uint8_t verde, uint8_t azul)
{
    for (uint32_t i = 0U; i < LED_RGB_BREATH_TABLE_SIZE; i++)
    {
        uint32_t val  = breathTable[i];                 /* Brillo de este paso */
        uint32_t base = i * LED_RGB_DMA_BURST_CHANNELS; /* Posicion de los 4 valores de este paso */

        /* Color activo: brillo de la tabla. Color inactivo: brillo 0 (apagado).
         * aplicar_polaridad() invierte los valores si el LED es de anodo comun. */
        breathBurstTable[base + 0U] = aplicar_polaridad((rojo  != 0U) ? val : 0U); /* CCR1 -> Rojo (PA6) */
        breathBurstTable[base + 1U] = aplicar_polaridad((verde != 0U) ? val : 0U); /* CCR2 -> Verde (PA7) */
        breathBurstTable[base + 2U] = 0U;                                          /* CCR3 -> no se usa */
        breathBurstTable[base + 3U] = aplicar_polaridad((azul  != 0U) ? val : 0U); /* CCR4 -> Azul (PB1) */
    }
}

/* Detiene la rafaga DMA (si estaba corriendo) para poder escribir los CCR a mano */
static void led_rgb_detener_dma(void)
{
    if (estado_rgb.modo == LED_RGB_MODO_RESPIRACION)
    {
        /* 1. El TIM3 deja de pedir transferencias al DMA en cada update (bit UDE de TIM3_DIER) */
        __HAL_TIM_DISABLE_DMA(&htim3_rgb, TIM_DMA_UPDATE);
        /* 2. Detiene el DMA1 Stream2 y ESPERA a que quede libre (version bloqueante).
         *    Si se usara la version con interrupcion, un rgbRespirar inmediato fallaria
         *    porque el DMA todavia estaria "ocupado" terminando de detenerse. */
        (void)HAL_DMA_Abort(&hdma_tim3_up);
        /* 3. Le avisa a HAL que la rafaga ya no esta activa, para poder arrancar otra */
        htim3_rgb.DMABurstState = HAL_DMA_BURST_STATE_READY;
    }
}

/* Inicializa los pines, el TIM3 en modo PWM (3 canales) y el DMA1_Stream2 */
void led_rgb_init(void)
{
    GPIO_InitTypeDef gpio = {0};    /* Estructura temporal para configurar pines GPIO */
    TIM_OC_InitTypeDef oc = {0};    /* Estructura temporal para configurar los canales PWM */

    __HAL_RCC_GPIOA_CLK_ENABLE();   /* Habilita el reloj del puerto A (PA6 y PA7) */
    __HAL_RCC_GPIOB_CLK_ENABLE();   /* Habilita el reloj del puerto B (PB1) */
    __HAL_RCC_TIM3_CLK_ENABLE();    /* Habilita el reloj del temporizador TIM3 */

    /* ---------- 1. Pines en funcion alterna AF2 (TIM3) ---------- */
    gpio.Pin       = GPIO_PIN_6 | GPIO_PIN_7; /* PA6 (Rojo) y PA7 (Verde) */
    gpio.Mode      = GPIO_MODE_AF_PP;         /* Funcion alterna, salida push-pull */
    gpio.Pull      = GPIO_NOPULL;             /* Sin resistencias pull-up ni pull-down */
    gpio.Speed     = GPIO_SPEED_FREQ_LOW;     /* Velocidad baja: suficiente para 1 kHz */
    gpio.Alternate = GPIO_AF2_TIM3;           /* Conecta internamente el pin al TIM3 (AF2) */
    HAL_GPIO_Init(GPIOA, &gpio);              /* Aplica la configuracion al puerto GPIOA */

    gpio.Pin = GPIO_PIN_1;                    /* PB1 (Azul - TIM3_CH4) */
    HAL_GPIO_Init(GPIOB, &gpio);              /* Misma configuracion AF2 en el puerto GPIOB */

    /* ---------- 2. Base de tiempo del TIM3 (PWM de 1 kHz) ---------- */
    htim3_rgb.Instance               = TIM3;                          /* Temporizador TIM3 */
    htim3_rgb.Init.Prescaler         = LED_RGB_PWM_PRESCALER;         /* 100 MHz / 100 = 1 MHz */
    htim3_rgb.Init.CounterMode       = TIM_COUNTERMODE_UP;            /* Cuenta hacia arriba */
    htim3_rgb.Init.Period            = LED_RGB_PWM_PERIOD;            /* 999 -> 1000 pasos (1 ms) */
    htim3_rgb.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;        /* Sin division adicional */
    htim3_rgb.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE; /* Evita glitches al cambiar ARR */
    HAL_TIM_PWM_Init(&htim3_rgb);                                     /* Inicializa TIM3 en modo PWM */

    /* ---------- 3. Los 3 canales PWM ---------- */
    oc.OCMode     = TIM_OCMODE_PWM1;        /* Salida en alto mientras CNT < CCRx */
    oc.Pulse      = 0U;                     /* Arranca apagado */
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;    /* Activo en nivel alto */
    oc.OCFastMode = TIM_OCFAST_DISABLE;     /* Sin modo rapido */

    HAL_TIM_PWM_ConfigChannel(&htim3_rgb, &oc, TIM_CHANNEL_1); /* Canal 1 (PA6 - Rojo) */
    HAL_TIM_PWM_ConfigChannel(&htim3_rgb, &oc, TIM_CHANNEL_2); /* Canal 2 (PA7 - Verde) */
    HAL_TIM_PWM_ConfigChannel(&htim3_rgb, &oc, TIM_CHANNEL_4); /* Canal 4 (PB1 - Azul) */

    BuildBreathTable();             /* Genera la tabla senoidal una sola vez */

    /* ---------- 4. DMA1 Stream2 Canal 5 = peticion TIM3_UP (tabla 28 del RM0383) ---------- */
    __HAL_RCC_DMA1_CLK_ENABLE();    /* Habilita el reloj del controlador DMA1 */

    hdma_tim3_up.Instance                 = DMA1_Stream2;          /* Stream 2 del DMA1 */
    hdma_tim3_up.Init.Channel             = DMA_CHANNEL_5;         /* Canal 5 = TIM3_UP */
    hdma_tim3_up.Init.Direction           = DMA_MEMORY_TO_PERIPH;  /* De la tabla (RAM) al TIM3 */
    hdma_tim3_up.Init.PeriphInc           = DMA_PINC_DISABLE;      /* Siempre escribe en TIM3->DMAR */
    hdma_tim3_up.Init.MemInc              = DMA_MINC_ENABLE;       /* Avanza por la tabla */
    hdma_tim3_up.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;   /* Registros de 32 bits */
    hdma_tim3_up.Init.MemDataAlignment    = DMA_MDATAALIGN_WORD;   /* Tabla de uint32_t */
    hdma_tim3_up.Init.Mode                = DMA_CIRCULAR;          /* Al terminar la tabla vuelve a empezar */
    hdma_tim3_up.Init.Priority            = DMA_PRIORITY_MEDIUM;   /* Prioridad media */
    hdma_tim3_up.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;  /* Transferencia directa */
    HAL_DMA_Init(&hdma_tim3_up);                                   /* Escribe la configuracion en el DMA */

    /* Enlaza el DMA con el evento Update del TIM3 */
    __HAL_LINKDMA(&htim3_rgb, hdma[TIM_DMA_ID_UPDATE], hdma_tim3_up);

    /* Interrupcion del DMA1_Stream2 en el NVIC (la atiende stm32f4xx_it.c) */
    HAL_NVIC_SetPriority(DMA1_Stream2_IRQn, 5U, 0U);
    HAL_NVIC_EnableIRQ(DMA1_Stream2_IRQn);

    /* ---------- 5. Encender las salidas PWM ---------- */
    HAL_TIM_PWM_Start(&htim3_rgb, TIM_CHANNEL_1);
    HAL_TIM_PWM_Start(&htim3_rgb, TIM_CHANNEL_2);
    HAL_TIM_PWM_Start(&htim3_rgb, TIM_CHANNEL_4);

    /* Estado inicial: los 3 colores respirando juntos (sirve para probar el hardware) */
    estado_rgb.modo = LED_RGB_MODO_FIJO;  /* Aun no hay DMA corriendo */
    led_rgb_respirar(1U, 1U, 1U);
}

/* MODO FIJO: brillo de cada color en porcentaje (0 = apagado, 100 = maximo) */
void led_rgb_set_color(uint8_t r, uint8_t g, uint8_t b)
{
    led_rgb_detener_dma();          /* Si estaba respirando, se detiene el DMA primero */

    __HAL_TIM_SET_COMPARE(&htim3_rgb, TIM_CHANNEL_1, porcentaje_a_ccr(r)); /* Rojo  (PA6) */
    __HAL_TIM_SET_COMPARE(&htim3_rgb, TIM_CHANNEL_2, porcentaje_a_ccr(g)); /* Verde (PA7) */
    __HAL_TIM_SET_COMPARE(&htim3_rgb, TIM_CHANNEL_4, porcentaje_a_ccr(b)); /* Azul  (PB1) */

    /* Guarda el estado para la OLED y el comando rgbEstado */
    estado_rgb.modo = LED_RGB_MODO_FIJO;
    estado_rgb.r = (r > 100U) ? 100U : r;
    estado_rgb.g = (g > 100U) ? 100U : g;
    estado_rgb.b = (b > 100U) ? 100U : b;
}

/* MODO RESPIRACION: los colores marcados con 1 suben y bajan de brillo con el DMA */
void led_rgb_respirar(uint8_t r, uint8_t g, uint8_t b)
{
    led_rgb_detener_dma();          /* Detiene una rafaga anterior antes de cambiar la tabla */
    led_rgb_set_breath_colors(r, g, b); /* Reescribe la tabla con los colores elegidos */

    /* Arranca la rafaga DMA: en cada TIM3_UP copia 4 palabras hacia CCR1..CCR4 */
    HAL_TIM_DMABurst_MultiWriteStart(&htim3_rgb,
                                     TIM_DMABASE_CCR1,                /* Primer registro destino */
                                     TIM_DMA_UPDATE,                  /* Lo dispara el desborde */
                                     breathBurstTable,                /* Tabla origen */
                                     TIM_DMABURSTLENGTH_4TRANSFERS,   /* CCR1, CCR2, CCR3, CCR4 */
                                     LED_RGB_BREATH_TABLE_SIZE * LED_RGB_DMA_BURST_CHANNELS);

    /* Guarda el estado: en respiracion se muestra 100 % en los colores activos */
    estado_rgb.modo = LED_RGB_MODO_RESPIRACION;
    estado_rgb.r = (r != 0U) ? 100U : 0U;
    estado_rgb.g = (g != 0U) ? 100U : 0U;
    estado_rgb.b = (b != 0U) ? 100U : 0U;
}

/* Representa un nivel (0 a 100 %) como color: Verde -> Amarillo -> Rojo */
void led_rgb_set_nivel(uint8_t porcentaje)
{
    uint8_t rojo  = 0U;             /* Brillo calculado del rojo (0-100 %) */
    uint8_t verde = 0U;             /* Brillo calculado del verde (0-100 %) */

    if (porcentaje > 100U)          /* Recorta al 100 % */
    {
        porcentaje = 100U;
    }

    if (porcentaje <= 50U)          /* 0 % a 50 %: de Verde a Amarillo */
    {
        rojo  = (uint8_t)(porcentaje * 2U);           /* El rojo sube de 0 a 100 % */
        verde = 100U;                                 /* El verde se queda al maximo */
    }
    else                            /* 51 % a 100 %: de Amarillo a Rojo */
    {
        rojo  = 100U;                                 /* El rojo se queda al maximo */
        verde = (uint8_t)((100U - porcentaje) * 2U);  /* El verde baja de 100 a 0 % */
    }

    led_rgb_set_color(rojo, verde, 0U); /* Aplica la mezcla (azul apagado) */
}

/* Apaga por completo los tres colores del LED RGB */
void led_rgb_apagar(void)
{
    led_rgb_set_color(0U, 0U, 0U);
}

/* Devuelve una copia del estado actual (modo y porcentaje de cada color) */
led_rgb_estado_t led_rgb_get_estado(void)
{
    return estado_rgb;
}
