/* ============================================================================
 * bus_i2c1.c - Bus I2C1 compartido en PB8 (SCL) y PB9 (SDA)
 *
 * Para que sirve este codigo:
 *   Configura UNA sola vez el periferico I2C1, que comparten dos dispositivos:
 *     - RTC externo  -> direccion 0x68
 *     - Pantalla OLED -> direccion 0x3C
 *   Ademas:
 *     - Recupera el bus si quedo "trabado" (ver bus_i2c1_recuperar).
 *     - Permite escanear el bus para ver que direcciones responden (util desde el depurador).
 *
 * Por que open-drain con pull-up:
 *   En I2C varios dispositivos comparten los mismos 2 cables. Ninguno pone 1
 *   activamente: solo pueden "jalar a 0" (open-drain). El 1 lo pone la
 *   resistencia de pull-up. Asi, si dos dispositivos hablan a la vez, nadie
 *   hace corto: el 0 siempre gana.
 * ============================================================================ */

#include "bus_i2c1.h"

#define I2C1_PUERTO        GPIOB
#define I2C1_PIN_SCL       GPIO_PIN_8
#define I2C1_PIN_SDA       GPIO_PIN_9
#define I2C1_PULSOS_RECUP  9U          /* 9 pulsos de reloj liberan a cualquier esclavo */

/* Estructura global que guarda el estado del hardware I2C1 */
I2C_HandleTypeDef hi2c1 = {0};

/* Espera corta de unos microsegundos (lazo de conteo, no necesita timer) */
static void espera_corta(void)
{
    for (volatile uint32_t i = 0U; i < 500U; i++)
    {
    }
}

/* ----------------------------------------------------------------------------
 * Recuperacion del bus.
 * Si el MCU se reinicia en medio de una transferencia (por ejemplo, al
 * programarlo mientras enviaba datos a la OLED), el esclavo puede quedarse
 * sosteniendo SDA en 0 esperando mas pulsos de reloj. Entonces el I2C1 ve el
 * bus "ocupado" (bandera BUSY) y NINGUN dispositivo vuelve a responder.
 * Solucion (nota de la hoja de errata del STM32F4 y de la norma I2C):
 *   1. Manejar SCL y SDA a mano como salidas open-drain.
 *   2. Dar hasta 9 pulsos en SCL hasta que el esclavo suelte SDA.
 *   3. Generar una condicion de STOP (SDA sube mientras SCL esta en 1).
 * ---------------------------------------------------------------------------- */
static void bus_i2c1_recuperar(void)
{
    GPIO_InitTypeDef gpio = {0};

    /* 1. Pines como salidas open-drain normales, ambos en 1 (sueltos) */
    HAL_GPIO_WritePin(I2C1_PUERTO, I2C1_PIN_SCL | I2C1_PIN_SDA, GPIO_PIN_SET);
    gpio.Pin   = I2C1_PIN_SCL | I2C1_PIN_SDA;
    gpio.Mode  = GPIO_MODE_OUTPUT_OD;
    gpio.Pull  = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(I2C1_PUERTO, &gpio);
    espera_corta();

    /* 2. Pulsos de reloj mientras el esclavo tenga SDA abajo */
    for (uint8_t i = 0U; i < I2C1_PULSOS_RECUP; i++)
    {
        if (HAL_GPIO_ReadPin(I2C1_PUERTO, I2C1_PIN_SDA) == GPIO_PIN_SET)
        {
            break;                                   /* SDA ya esta libre */
        }
        HAL_GPIO_WritePin(I2C1_PUERTO, I2C1_PIN_SCL, GPIO_PIN_RESET); /* SCL = 0 */
        espera_corta();
        HAL_GPIO_WritePin(I2C1_PUERTO, I2C1_PIN_SCL, GPIO_PIN_SET);   /* SCL = 1 */
        espera_corta();
    }

    /* 3. Condicion de STOP: con SCL en 1, SDA pasa de 0 a 1 */
    HAL_GPIO_WritePin(I2C1_PUERTO, I2C1_PIN_SDA, GPIO_PIN_RESET);
    espera_corta();
    HAL_GPIO_WritePin(I2C1_PUERTO, I2C1_PIN_SCL, GPIO_PIN_SET);
    espera_corta();
    HAL_GPIO_WritePin(I2C1_PUERTO, I2C1_PIN_SDA, GPIO_PIN_SET);
    espera_corta();
}

void bus_i2c1_init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    /* Si I2C1 ya fue inicializado (por la OLED o el RTC), no se repite */
    if (hi2c1.State != HAL_I2C_STATE_RESET)
    {
        return;
    }

    /* 1. Enciende el reloj del puerto GPIOB y del periferico I2C1 */
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_I2C1_CLK_ENABLE();

    /* 2. Libera el bus por si un esclavo quedo trabado tras un reset */
    bus_i2c1_recuperar();

    /* 3. Reinicia el periferico I2C1 (borra una bandera BUSY que haya quedado pegada) */
    __HAL_RCC_I2C1_FORCE_RESET();
    __HAL_RCC_I2C1_RELEASE_RESET();

    /* 4. PB8 (SCL) y PB9 (SDA) en funcion alterna I2C1, open-drain con pull-up */
    GPIO_InitStruct.Pin       = I2C1_PIN_SCL | I2C1_PIN_SDA;
    GPIO_InitStruct.Mode      = GPIO_MODE_AF_OD;          /* Open-drain: obligatorio en I2C */
    GPIO_InitStruct.Pull      = GPIO_PULLUP;              /* Pull-up interno (~40 kOhm, de apoyo) */
    GPIO_InitStruct.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF4_I2C1;            /* AF4 = I2C1 */
    HAL_GPIO_Init(I2C1_PUERTO, &GPIO_InitStruct);

    /* 5. I2C1 en modo estandar a 100 kHz (lo soportan el DS1307, el DS3231 y la OLED) */
    hi2c1.Instance             = I2C1;
    hi2c1.Init.ClockSpeed      = 100000U;                 /* 100 kHz */
    hi2c1.Init.DutyCycle       = I2C_DUTYCYCLE_2;         /* Solo importa en modo rapido */
    hi2c1.Init.OwnAddress1     = 0U;                      /* El STM32 es el maestro */
    hi2c1.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT; /* Direcciones de 7 bits */
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2     = 0U;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE;   /* Permite que el esclavo estire el reloj */

    if (HAL_I2C_Init(&hi2c1) != HAL_OK)
    {
        while (1) { }
    }
}

/* Pregunta en las 127 direcciones quien responde. Guarda hasta 'max' direcciones
 * encontradas en 'lista' y retorna cuantas encontro. */
uint8_t bus_i2c1_escanear(uint8_t *lista, uint8_t max)
{
    uint8_t encontrados = 0U;

    for (uint8_t dir = 1U; dir < 128U; dir++)
    {
        /* 1 intento con 5 ms de espera: si responde con ACK, existe */
        if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(dir << 1), 1U, 5U) == HAL_OK)
        {
            if (encontrados < max)
            {
                lista[encontrados] = dir;
            }
            encontrados++;
        }
    }
    return encontrados;
}

/* Estado de las lineas: 1 = en alto (libre), 0 = alguien la sostiene abajo */
uint8_t bus_i2c1_leer_scl(void)
{
    return (HAL_GPIO_ReadPin(I2C1_PUERTO, I2C1_PIN_SCL) == GPIO_PIN_SET) ? 1U : 0U;
}

uint8_t bus_i2c1_leer_sda(void)
{
    return (HAL_GPIO_ReadPin(I2C1_PUERTO, I2C1_PIN_SDA) == GPIO_PIN_SET) ? 1U : 0U;
}
