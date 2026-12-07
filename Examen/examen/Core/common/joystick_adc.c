/* ============================================================================
 * joystick_adc.c - Lectura del joystick con ADC1 (2 canales) + TIM2 + DMA2
 *                  y boton SW del joystick con interrupcion externa (EXTI)
 *
 * Para que sirve este codigo (puntos 3.d y 5 del examen: sensor asignado):
 *   a. Convierte 2 canales analogicos con resolucion de 12 bits (0 a 4095):
 *        - PA0 = ADC1_IN0 -> VRX del joystick
 *        - PA1 = ADC1_IN1 -> VRY del joystick
 *   b. La velocidad de muestreo la fija el TIM2. El ADC se dispara SOLO por
 *      hardware con la senal TRGO del TIM2 (no usamos la interrupcion del
 *      TIM2). Esto se logra con los bits del registro ADC_CR2:
 *        - EXTEN  = 01   -> disparo externo en flanco de subida
 *        - EXTSEL = 0110 -> la fuente del disparo es TIM2_TRGO
 *      La frecuencia se cambia por UART con el comando  adcFrecuencia <Hz>.
 *   c. Los datos se guardan en DOS arreglos de 512 datos tipo uint16_t
 *      (uint16_t porque un dato de 12 bits no cabe en uint8_t y uint32_t
 *      desperdiciaria memoria).
 *   d. Los datos se imprimen por UART con el comando  adcImprimir.
 *
 * Como funciona el DMA:
 *   - En cada disparo del TIM2 el ADC convierte IN0 y luego IN1 (modo scan).
 *   - El DMA2 Stream0 Canal0 copia cada resultado a adc_buffer_dma[] de forma
 *     intercalada: [X0, Y0, X1, Y1, X2, Y2, ...] (1024 posiciones = 512 pares).
 *   - El DMA esta en modo circular: al llegar al final vuelve a empezar.
 *   - Cuando se pide una captura (comando adcCapturar), al terminar la vuelta
 *     completa el buffer se separa en joy_x_datos[512] y joy_y_datos[512].
 *
 * Boton SW:
 *   - Conectado en PB0 (JOY_SW_PIN), linea de interrupcion EXTI0.
 *     Usa pull-up interno: suelto = 1,
 *     presionado = 0, y genera una interrupcion en el flanco de bajada.
 * ============================================================================ */

#include "joystick_adc.h"

/* ---------------------- Constantes internas ---------------------- */
#define ADC_TIM_CLOCK_HZ      100000000UL   /* Reloj del TIM2: APB1 (50 MHz) x 2 = 100 MHz */
#define JOY_SW_ANTIRREBOTE_MS 200U          /* Tiempo minimo entre dos pulsaciones validas */

/* Posicion de cada eje dentro de un par [PA0, PA1] del buffer del DMA */
#if JOY_INTERCAMBIAR_EJES
#define JOY_POS_X             1U            /* X = PA1 (VRY del modulo) */
#define JOY_POS_Y             0U            /* Y = PA0 (VRX del modulo) */
#else
#define JOY_POS_X             0U            /* X = PA0 (VRX) */
#define JOY_POS_Y             1U            /* Y = PA1 (VRY) */
#endif

/* ---------------------- Manejadores globales ---------------------- */
/* (sin static: stm32f4xx_it.c los necesita para atender las interrupciones) */
ADC_HandleTypeDef hadc1    = {0};   /* Estado y configuracion del ADC1 */
DMA_HandleTypeDef hdma_adc1 = {0};  /* Estado y configuracion del DMA2 Stream0 */
static TIM_HandleTypeDef htim2_adc = {0}; /* TIM2: solo genera el disparo, sin interrupcion */

/* ---------------------- Memoria de datos ---------------------- */
/* Buffer que llena el DMA: X y Y intercalados (2 canales x 512 muestras) */
static volatile uint16_t adc_buffer_dma[JOY_NUM_CANALES * JOY_NUM_MUESTRAS];

/* Arreglos finales que pide el examen: 512 datos por cada senal */
uint16_t joy_x_datos[JOY_NUM_MUESTRAS];  /* Senal del canal VRX (PA0) */
uint16_t joy_y_datos[JOY_NUM_MUESTRAS];  /* Senal del canal VRY (PA1) */

/* Ultimo valor leido de cada eje (lo usa la OLED en tiempo real) */
static volatile uint16_t ultimo_x = 2048U;
static volatile uint16_t ultimo_y = 2048U;

/* Banderas de la captura: 'volatile' porque se modifican dentro de una interrupcion */
static volatile uint8_t captura_pedida = 0U;  /* 1 = el usuario pidio una captura */
static volatile uint8_t captura_lista  = 0U;  /* 1 = los arreglos ya tienen datos nuevos */

/* Frecuencia de muestreo actual en Hz */
static uint32_t frecuencia_muestreo = JOY_FS_DEFECTO_HZ;

/* Bandera del boton SW: la pone la interrupcion y la consume app_loop() */
static volatile uint8_t sw_presionado = 0U;
static volatile uint32_t sw_ultimo_tick = 0U;

/* =========================================================================
 * 1. Pines analogicos PA0 y PA1
 * ========================================================================= */
static void joystick_gpio_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();             /* Reloj del puerto A */

    gpio.Pin  = GPIO_PIN_0 | GPIO_PIN_1;      /* PA0 (VRX) y PA1 (VRY) */
    gpio.Mode = GPIO_MODE_ANALOG;             /* Modo analogico: el pin va directo al ADC */
    gpio.Pull = GPIO_NOPULL;                  /* Sin resistencias (alterarian el voltaje medido) */
    HAL_GPIO_Init(GPIOA, &gpio);
}

/* =========================================================================
 * 2. TIM2: genera la senal TRGO que dispara el ADC
 * ========================================================================= */
static void joystick_timer_init(void)
{
    TIM_MasterConfigTypeDef master = {0};

    __HAL_RCC_TIM2_CLK_ENABLE();              /* Reloj del TIM2 */

    htim2_adc.Instance               = TIM2;                          /* TIM2 (contador de 32 bits) */
    htim2_adc.Init.Prescaler         = 0U;                            /* Sin dividir: cuenta a 100 MHz */
    htim2_adc.Init.CounterMode       = TIM_COUNTERMODE_UP;            /* Cuenta hacia arriba */
    htim2_adc.Init.Period            = (ADC_TIM_CLOCK_HZ / frecuencia_muestreo) - 1U; /* ARR segun fs */
    htim2_adc.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim2_adc.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE; /* El nuevo ARR entra en el siguiente ciclo */
    HAL_TIM_Base_Init(&htim2_adc);

    /* TRGO = evento de update: cada vez que el TIM2 se desborda manda un pulso al ADC.
     * Esto escribe los bits MMS = 010 del registro TIM2_CR2. */
    master.MasterOutputTrigger = TIM_TRGO_UPDATE;
    master.MasterSlaveMode     = TIM_MASTERSLAVEMODE_DISABLE;
    HAL_TIMEx_MasterConfigSynchronization(&htim2_adc, &master);
}

/* =========================================================================
 * 3. DMA2 Stream0 Canal0 = peticion del ADC1 (tabla 28 del RM0383)
 * ========================================================================= */
static void joystick_dma_init(void)
{
    __HAL_RCC_DMA2_CLK_ENABLE();              /* Reloj del DMA2 */

    hdma_adc1.Instance                 = DMA2_Stream0;           /* Stream 0 del DMA2 */
    hdma_adc1.Init.Channel             = DMA_CHANNEL_0;          /* Canal 0 = ADC1 */
    hdma_adc1.Init.Direction           = DMA_PERIPH_TO_MEMORY;   /* Del ADC1->DR a la RAM */
    hdma_adc1.Init.PeriphInc           = DMA_PINC_DISABLE;       /* Siempre lee el mismo registro DR */
    hdma_adc1.Init.MemInc              = DMA_MINC_ENABLE;        /* Avanza en el buffer */
    hdma_adc1.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;/* Lee 16 bits del ADC */
    hdma_adc1.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD;/* Guarda 16 bits (uint16_t) */
    hdma_adc1.Init.Mode                = DMA_CIRCULAR;           /* Al llenar el buffer vuelve a empezar */
    hdma_adc1.Init.Priority            = DMA_PRIORITY_HIGH;      /* Alta: no se pueden perder muestras */
    hdma_adc1.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;   /* Transferencia directa */
    HAL_DMA_Init(&hdma_adc1);

    /* Enlaza el DMA con el ADC1 para que HAL_ADC_Start_DMA lo use */
    __HAL_LINKDMA(&hadc1, DMA_Handle, hdma_adc1);

    /* Interrupcion del DMA2_Stream0 (avisa cuando se lleno la mitad y todo el buffer) */
    HAL_NVIC_SetPriority(DMA2_Stream0_IRQn, 4U, 0U);
    HAL_NVIC_EnableIRQ(DMA2_Stream0_IRQn);
}

/* =========================================================================
 * 4. ADC1: 12 bits, 2 canales en modo scan, disparo externo TIM2_TRGO
 * ========================================================================= */
static void joystick_adc1_init(void)
{
    ADC_ChannelConfTypeDef canal = {0};

    __HAL_RCC_ADC1_CLK_ENABLE();              /* Reloj del ADC1 (bus APB2 = 100 MHz) */

    hadc1.Instance                   = ADC1;
    hadc1.Init.ClockPrescaler        = ADC_CLOCK_SYNC_PCLK_DIV4;      /* ADCCLK = 100/4 = 25 MHz (max 36 MHz) */
    hadc1.Init.Resolution            = ADC_RESOLUTION_12B;            /* 12 bits: valores de 0 a 4095 */
    hadc1.Init.ScanConvMode          = ENABLE;                        /* Convierte los 2 canales en secuencia */
    hadc1.Init.ContinuousConvMode    = DISABLE;                       /* Espera cada disparo del TIM2 */
    hadc1.Init.DiscontinuousConvMode = DISABLE;
    hadc1.Init.ExternalTrigConvEdge  = ADC_EXTERNALTRIGCONVEDGE_RISING; /* EXTEN  = 01  (flanco de subida) */
    hadc1.Init.ExternalTrigConv      = ADC_EXTERNALTRIGCONV_T2_TRGO;    /* EXTSEL = 0110 (TIM2_TRGO) */
    hadc1.Init.DataAlign             = ADC_DATAALIGN_RIGHT;           /* Dato alineado a la derecha en DR */
    hadc1.Init.NbrOfConversion       = JOY_NUM_CANALES;               /* 2 conversiones por disparo */
    hadc1.Init.DMAContinuousRequests = ENABLE;                        /* El DMA sigue pidiendo datos (circular) */
    hadc1.Init.EOCSelection          = ADC_EOC_SEQ_CONV;              /* Fin de conversion al terminar la secuencia */
    HAL_ADC_Init(&hadc1);                     /* Aqui HAL escribe EXTEN y EXTSEL en ADC1->CR2 */

    /* Tiempo de muestreo: 56 ciclos. Una secuencia de 2 canales tarda
     * 2 * (56 + 12) / 25 MHz = 5,4 us  -> soporta hasta ~180 kHz de disparo. */
    canal.SamplingTime = ADC_SAMPLETIME_56CYCLES;

    canal.Channel = ADC_CHANNEL_0;            /* PA0 = VRX */
    canal.Rank    = 1U;                       /* Primero en la secuencia */
    HAL_ADC_ConfigChannel(&hadc1, &canal);

    canal.Channel = ADC_CHANNEL_1;            /* PA1 = VRY */
    canal.Rank    = 2U;                       /* Segundo en la secuencia */
    HAL_ADC_ConfigChannel(&hadc1, &canal);
}

/* =========================================================================
 * 5. Boton SW con interrupcion externa (EXTI)
 * ========================================================================= */
static void joystick_sw_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    JOY_SW_CLK_ENABLE();                      /* Reloj del puerto del boton */
    __HAL_RCC_SYSCFG_CLK_ENABLE();            /* SYSCFG elige que puerto va a cada linea EXTI */

    gpio.Pin  = JOY_SW_PIN;
    gpio.Mode = GPIO_MODE_IT_FALLING;         /* Interrupcion al presionar (de 1 a 0) */
    gpio.Pull = GPIO_PULLUP;                  /* Pull-up interno: suelto = 1 */
    HAL_GPIO_Init(JOY_SW_PUERTO, &gpio);

    HAL_NVIC_SetPriority(JOY_SW_IRQn, 7U, 0U);/* Prioridad baja: no es urgente */
    HAL_NVIC_EnableIRQ(JOY_SW_IRQn);
}

/* =========================================================================
 * Funciones publicas
 * ========================================================================= */

/* Configura todo y arranca el muestreo continuo */
void joystick_init(void)
{
    joystick_gpio_init();     /* 1. PA0 y PA1 analogicos */
    joystick_timer_init();    /* 2. TIM2 con TRGO */
    joystick_dma_init();      /* 3. DMA2 Stream0 */
    joystick_adc1_init();     /* 4. ADC1 con EXTEN/EXTSEL */
    joystick_sw_init();       /* 5. Boton SW */

    /* Arranca el ADC con DMA: queda esperando los disparos del TIM2 */
    HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_buffer_dma, JOY_NUM_CANALES * JOY_NUM_MUESTRAS);

    /* Arranca el TIM2 SIN interrupcion (solo genera TRGO para el ADC) */
    HAL_TIM_Base_Start(&htim2_adc);
}

/* Cambia la frecuencia de muestreo (comando adcFrecuencia). Retorna 1 si fue valida. */
uint8_t joystick_set_frecuencia(uint32_t frecuencia_hz)
{
    if ((frecuencia_hz < JOY_FS_MIN_HZ) || (frecuencia_hz > JOY_FS_MAX_HZ))
    {
        return 0U;                            /* Fuera de rango: no se cambia nada */
    }

    frecuencia_muestreo = frecuencia_hz;

    /* Nuevo ARR = 100 MHz / fs - 1 (ej. 20 kHz -> 4999) */
    __HAL_TIM_SET_AUTORELOAD(&htim2_adc, (ADC_TIM_CLOCK_HZ / frecuencia_hz) - 1U);
    __HAL_TIM_SET_COUNTER(&htim2_adc, 0U);    /* Reinicia la cuenta para aplicar el cambio ya */
    return 1U;
}

/* Frecuencia de muestreo actual en Hz */
uint32_t joystick_get_frecuencia(void)
{
    return frecuencia_muestreo;
}

/* Pide una captura nueva de 512 muestras por canal (comando adcCapturar) */
void joystick_pedir_captura(void)
{
    captura_lista  = 0U;
    captura_pedida = 1U;      /* La interrupcion del DMA hara la copia */
}

/* Retorna 1 si ya hay una captura completa en joy_x_datos[] y joy_y_datos[] */
uint8_t joystick_captura_lista(void)
{
    return captura_lista;
}

/* Ultimos valores medidos (0-4095) para mostrarlos en la OLED */
uint16_t joystick_get_x(void) { return ultimo_x; }
uint16_t joystick_get_y(void) { return ultimo_y; }

/* Retorna 1 una sola vez por cada pulsacion del boton SW */
uint8_t joystick_sw_leer(void)
{
    if (sw_presionado != 0U)
    {
        sw_presionado = 0U;   /* Consume el evento */
        return 1U;
    }
    return 0U;
}

/* =========================================================================
 * Callbacks de HAL (se ejecutan dentro de las interrupciones)
 * ========================================================================= */

/* El DMA lleno la PRIMERA mitad del buffer: guardamos el ultimo par como valor actual */
void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1)
    {
        uint32_t i = (JOY_NUM_CANALES * JOY_NUM_MUESTRAS / 2U) - 2U; /* Ultimo par de la mitad */
        ultimo_x = adc_buffer_dma[i + JOY_POS_X];
        ultimo_y = adc_buffer_dma[i + JOY_POS_Y];
    }
}

/* El DMA lleno TODO el buffer (512 pares nuevos) */
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1)
    {
        uint32_t ultimo = (JOY_NUM_CANALES * JOY_NUM_MUESTRAS) - 2U; /* Ultimo par del buffer */
        ultimo_x = adc_buffer_dma[ultimo + JOY_POS_X];
        ultimo_y = adc_buffer_dma[ultimo + JOY_POS_Y];

        /* Si el usuario pidio captura: separamos X y Y en sus arreglos de 512.
         * La copia toma pocos microsegundos, mucho menos que lo que el DMA tarda
         * en volver a escribir el inicio del buffer, asi que los datos son coherentes. */
        if (captura_pedida != 0U)
        {
            for (uint32_t n = 0U; n < JOY_NUM_MUESTRAS; n++)
            {
                joy_x_datos[n] = adc_buffer_dma[(2U * n) + JOY_POS_X];  /* Eje horizontal */
                joy_y_datos[n] = adc_buffer_dma[(2U * n) + JOY_POS_Y];  /* Eje vertical */
            }
            captura_pedida = 0U;
            captura_lista  = 1U;
        }
    }
}

/* Interrupcion del boton SW (con antirrebote por tiempo) */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == JOY_SW_PIN)
    {
        uint32_t ahora = HAL_GetTick();
        if ((ahora - sw_ultimo_tick) >= JOY_SW_ANTIRREBOTE_MS) /* Ignora rebotes mecanicos */
        {
            sw_ultimo_tick = ahora;
            sw_presionado  = 1U;
        }
    }
}
