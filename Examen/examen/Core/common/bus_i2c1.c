/* ============================================================================
 * bus_i2c1.c - Configuracion compartida del bus I2C1 en PB8 (SCL) y PB9 (SDA)
 * Usado simultaneamente por el modulo RTC externo (0x68) y la OLED (0x3C)
 * ============================================================================ */

#include "bus_i2c1.h"

/* Estructura global que guarda el estado del hardware I2C1 */
I2C_HandleTypeDef hi2c1 = {0};

void bus_i2c1_init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    /* Si I2C1 ya fue inicializado previamente (por ejemplo por la OLED o el RTC),
     * no lo reinicializamos dos veces */
    if (hi2c1.State != HAL_I2C_STATE_RESET)
    {
        return;
    }

    /* 1. Enciende el reloj del puerto GPIOB y del periferico I2C1 */
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_I2C1_CLK_ENABLE();

    /* 2. Configura PB8 (SCL) y PB9 (SDA) en modo Open-Drain con Pull-Up interno */
    GPIO_InitStruct.Pin       = GPIO_PIN_8 | GPIO_PIN_9;
    GPIO_InitStruct.Mode      = GPIO_MODE_AF_OD;         /* Open-Drain obligatorio para bus I2C */
    GPIO_InitStruct.Pull      = GPIO_PULLUP;             /* Resistencias pull-up de apoyo */
    GPIO_InitStruct.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF4_I2C1;           /* Funcion alternativa AF4 = I2C1 */
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    /* 3. Configura el periferico I2C1 en modo estandar (100 kHz, compatible con DS3231 y DS1307) */
    hi2c1.Instance             = I2C1;
    hi2c1.Init.ClockSpeed      = 100000U;                /* 100 kHz (Standard Mode) */
    hi2c1.Init.DutyCycle       = I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1     = 0U;                     /* El STM32 actua como Maestro (Master) */
    hi2c1.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT;/* Direcciones de 7 bits (0x68 y 0x3C) */
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2     = 0U;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE;

    if (HAL_I2C_Init(&hi2c1) != HAL_OK)
    {
        while (1) { }
    }
}