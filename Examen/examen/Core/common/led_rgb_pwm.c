#include "led_rgb_pwm.h"                /* Incluye las declaraciones y constantes del driver RGB */
#include "stm32f4xx_hal.h"          /* Incluye las funciones HAL y registros del STM32F4 */
#include <math.h>
#define LED_RGB_DMA_BURST_CHANNELS  4U

static uint32_t breathTable[LED_RGB_BREATH_TABLE_SIZE];
static uint32_t breathBurstTable[LED_RGB_BREATH_TABLE_SIZE * LED_RGB_DMA_BURST_CHANNELS];
static TIM_HandleTypeDef htim3_rgb; /* Manejador privado con la configuracion y estado de TIM3 */

/* Global (SIN static): vive todo el programa y stm32f4xx_it.c la necesitara en el Paso 6 */
DMA_HandleTypeDef hdma_tim3_up = {0};

/* Tabla persistente en RAM: el DMA guardara un puntero directo a este arreglo */
static uint32_t breathTable[LED_RGB_BREATH_TABLE_SIZE];

/* Llena la tabla con media onda senoidal (0 a pi) escalada al Period real */
static void BuildBreathTable(void)
{
    for (uint32_t i = 0U; i < LED_RGB_BREATH_TABLE_SIZE; i++)
    {
        float angle = ((float)i / (float)(LED_RGB_BREATH_TABLE_SIZE - 1U)) * 3.14159f;
        breathTable[i] = (uint32_t)(sinf(angle) * (float)LED_RGB_PWM_PERIOD);
    }
}

void led_rgb_set_breath_colors(uint8_t rojo, uint8_t verde, uint8_t azul)
{
    for (uint32_t i = 0U; i < LED_RGB_BREATH_TABLE_SIZE; i++)
    {
        uint32_t val = breathTable[i];
        uint32_t base = i * LED_RGB_DMA_BURST_CHANNELS;

        breathBurstTable[base + 0U] = (rojo  != 0U) ? val : 0U; /* CCR1 -> Canal 1 */
        breathBurstTable[base + 1U] = (verde != 0U) ? val : 0U; /* CCR2 -> Canal 2 */
        breathBurstTable[base + 2U] = 0U;                       /* CCR3 -> Canal 3 (sin usar) */
        breathBurstTable[base + 3U] = (azul  != 0U) ? val : 0U; /* CCR4 -> Canal 4 */
    }
}

/* Inicializa los pines fisicos y los 3 canales PWM en TIM3 */
void led_rgb_init(void)
{
    /* === ESTA PRIMERA PARTE SE QUEDA IGUAL === */
    GPIO_InitTypeDef gpio = {0};    /* Estructura temporal para configurar pines GPIO en ceros */
    TIM_OC_InitTypeDef oc = {0};    /* Estructura temporal para configurar los canales PWM */

    __HAL_RCC_GPIOA_CLK_ENABLE();   /* Habilita el reloj del puerto A (PA6 y PA7) */
    __HAL_RCC_GPIOB_CLK_ENABLE();   /* Habilita el reloj del puerto B (PB1) */
    __HAL_RCC_TIM3_CLK_ENABLE();    /* Habilita el reloj del temporizador TIM3 */

    gpio.Pin       = GPIO_PIN_6 | GPIO_PIN_7; /* Selecciona PA6 (Rojo) y PA7 (Verde) */
    gpio.Mode      = GPIO_MODE_AF_PP;         /* Funcion alternativa salida Push-Pull */
    gpio.Pull      = GPIO_NOPULL;             /* Sin resistencias pull-up ni pull-down */
    gpio.Speed     = GPIO_SPEED_FREQ_LOW;     /* Velocidad baja suficiente para PWM de LEDs */
    gpio.Alternate = GPIO_AF2_TIM3;           /* Conecta internamente PA6 y PA7 a TIM3 (AF2) */
    HAL_GPIO_Init(GPIOA, &gpio);              /* Aplica la configuracion al puerto GPIOA */

    gpio.Pin = GPIO_PIN_1;          /* Selecciona el pin PB1 (Azul - TIM3_CH4) */
    HAL_GPIO_Init(GPIOB, &gpio);    /* Aplica la misma configuracion AF2 al puerto GPIOB */

    /* === ESTA SEGUNDA PARTE ES LA QUE CAMBIA === */
    htim3_rgb.Instance               = TIM3;                         /* Selecciona el temporizador TIM3 */
    htim3_rgb.Init.Prescaler         = LED_RGB_PWM_PRESCALER;        /* Ajusta la frecuencia PWM segun SystemCoreClock */
    htim3_rgb.Init.CounterMode       = TIM_COUNTERMODE_UP;           /* El contador cuenta hacia arriba */
    htim3_rgb.Init.Period            = LED_RGB_PWM_PERIOD;           /* 999 -> 1000 pasos de ciclo util (0-999) */
    htim3_rgb.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;       /* Sin division adicional del reloj */
    htim3_rgb.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;/* Evita glitches al actualizar ARR */
    HAL_TIM_PWM_Init(&htim3_rgb);                                    /* Inicializa TIM3 en modo PWM */

    oc.OCMode     = TIM_OCMODE_PWM1;        /* Salida en alto mientras CNT < CCRx */
    oc.Pulse      = 0U;                     /* Valor inicial; el DMA sobrescribira CCR1 en el Paso 5 */
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;    /* Polaridad activa en nivel alto */
    oc.OCFastMode = TIM_OCFAST_DISABLE;     /* Desactiva modo rapido */

    HAL_TIM_PWM_ConfigChannel(&htim3_rgb, &oc, TIM_CHANNEL_1); /* Configura Canal 1 (PA6 - Rojo) */
    HAL_TIM_PWM_ConfigChannel(&htim3_rgb, &oc, TIM_CHANNEL_2); /* Configura Canal 2 (PA7 - Verde) */
    HAL_TIM_PWM_ConfigChannel(&htim3_rgb, &oc, TIM_CHANNEL_4); /* Configura Canal 4 (PB1 - Azul) */


    BuildBreathTable(); /* Genera la tabla de brillo una sola vez al inicializar */
    
    __HAL_RCC_DMA1_CLK_ENABLE();

    hdma_tim3_up.Instance                 = DMA1_Stream2;
    hdma_tim3_up.Init.Channel             = DMA_CHANNEL_5;
    hdma_tim3_up.Init.Direction           = DMA_MEMORY_TO_PERIPH;
    hdma_tim3_up.Init.PeriphInc           = DMA_PINC_DISABLE;
    hdma_tim3_up.Init.MemInc              = DMA_MINC_ENABLE;
    hdma_tim3_up.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
    hdma_tim3_up.Init.MemDataAlignment    = DMA_MDATAALIGN_WORD;
    hdma_tim3_up.Init.Mode                = DMA_CIRCULAR;
    hdma_tim3_up.Init.Priority            = DMA_PRIORITY_MEDIUM;
    hdma_tim3_up.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;

    HAL_DMA_Init(&hdma_tim3_up);

    /* Paso 4: enlazar DMA1_Stream2 al evento Update de TIM3 */
    __HAL_LINKDMA(&htim3_rgb, hdma[TIM_DMA_ID_UPDATE], hdma_tim3_up);

    /* Habilitar interrupcion de DMA1_Stream2 en el NVIC (el handler va en el Paso 6) */
    HAL_NVIC_SetPriority(DMA1_Stream2_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(DMA1_Stream2_IRQn);

    /* Estado inicial: los 3 colores respirando juntos para verificar hardware */
    led_rgb_set_breath_colors(1U, 1U, 1U);

    /* Arrancar rafaga DMA: en cada TIM3_UP copia 4 palabras hacia CCR1..CCR4 */
    HAL_TIM_DMABurst_MultiWriteStart(&htim3_rgb,
                                     TIM_DMABASE_CCR1,
                                     TIM_DMA_UPDATE,
                                     breathBurstTable,
                                     TIM_DMABURSTLENGTH_4TRANSFERS,
                                     LED_RGB_BREATH_TABLE_SIZE * LED_RGB_DMA_BURST_CHANNELS);

    /* Encender las salidas PWM de los 3 canales del RGB */
    HAL_TIM_PWM_Start(&htim3_rgb, TIM_CHANNEL_1);
    HAL_TIM_PWM_Start(&htim3_rgb, TIM_CHANNEL_2);
    HAL_TIM_PWM_Start(&htim3_rgb, TIM_CHANNEL_4); /* Cambia a TIM_CHANNEL_3 si tu azul usa CH3 */

}

/* Cambia el brillo de cada color entre 0 (apagado) y 255 (maximo) */
void led_rgb_set_color(uint8_t r, uint8_t g, uint8_t b)
{
#if LED_RGB_ANODO_COMUN             /* Invierte los valores solo si el LED es de anodo comun */
    r = (uint8_t)(255U - r);        /* Invierte intensidad del rojo */
    g = (uint8_t)(255U - g);        /* Invierte intensidad del verde */
    b = (uint8_t)(255U - b);        /* Invierte intensidad del azul */
#endif                              /* Fin del bloque condicional */

    __HAL_TIM_SET_COMPARE(&htim3_rgb, TIM_CHANNEL_1, r); /* Actualiza el ciclo util del Rojo (PA6) */
    __HAL_TIM_SET_COMPARE(&htim3_rgb, TIM_CHANNEL_2, g); /* Actualiza el ciclo util del Verde (PA7) */
    __HAL_TIM_SET_COMPARE(&htim3_rgb, TIM_CHANNEL_4, b); /* Actualiza el ciclo util del Azul (PB1) */
}

/* Representa un nivel de senal (0 a 100%) de forma continua: Verde -> Amarillo -> Rojo */
void led_rgb_set_nivel(uint8_t porcentaje)
{
    uint8_t rojo = 0U;              /* Variable local para calcular el brillo del canal rojo */
    uint8_t verde = 0U;             /* Variable local para calcular el brillo del canal verde */

    if (porcentaje > 100U)          /* Verifica si el valor recibido se paso del limite maximo (100%) */
    {
        porcentaje = 100U;          /* Recorta el valor a 100 para evitar calculos fuera de rango */
    }

    if (porcentaje <= 50U)          /* Tramo bajo a medio (0% a 50%): transicion de Verde a Amarillo */
    {
        rojo  = (uint8_t)((porcentaje * 255U) / 50U); /* Sube el rojo linealmente de 0 (en 0%) a 255 (en 50%) */
        verde = 255U;                                 /* Mantiene el verde al maximo en todo este tramo */
    }
    else                            /* Tramo medio a alto (51% a 100%): transicion de Amarillo a Rojo */
    {
        rojo  = 255U;                                           /* Mantiene el rojo al maximo en todo este tramo */
        verde = (uint8_t)(((100U - porcentaje) * 255U) / 50U);  /* Baja el verde linealmente de 255 (en 50%) a 0 (en 100%) */
    }

    led_rgb_set_color(rojo, verde, 0U); /* Aplica la mezcla calculada en los canales PWM (azul en 0) */
}

/* Apaga por completo los tres colores del LED RGB */
void led_rgb_apagar(void)
{
    led_rgb_set_color(0U, 0U, 0U);  /* Pone Rojo, Verde y Azul en 0 */
}