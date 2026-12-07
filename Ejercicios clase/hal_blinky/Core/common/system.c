/* ============================================================================
 * system.c - Configuracion del reloj principal y manejador de errores graves
 *
 * Que hace este codigo:
 * Arranca el "corazon" (reloj interno a 16 MHz) que marca el ritmo de trabajo
 * de todo el microcontrolador y sus perifericos. Ademas, incluye una funcion
 * de emergencia que detiene la placa de forma segura si ocurre un fallo grave
 * al encender algun componente.
 * ============================================================================ */

/* Libreria HAL de STM32 y cabecera propia de este modulo */
#include "stm32f4xx_hal.h"
#include "system.h"

/* Enciende el reloj interno (HSI a 16 MHz) y reparte esa velocidad a toda la placa */
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    /* 1. Activa el control de energia interna en modo de alto rendimiento */
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

    /* 2. Enciende el oscilador interno HSI (16 MHz) sin usar multiplicador PLL */
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    RCC_OscInitStruct.HSIState = RCC_HSI_ON;
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
    HAL_RCC_OscConfig(&RCC_OscInitStruct);

    /* 3. Reparte los 16 MHz por igual al procesador (SYSCLK/HCLK) y los perifericos (APB1/APB2) */
    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
    HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0);
}

/* Funcion de emergencia: si falla la configuracion de algun hardware, apaga
   las interrupciones y frena el programa aqui para evitar danos o fallos raros */
void Error_Handler(void)
{
    __disable_irq();
    while (1)
    {
        /* El programa se queda atrapado aqui hasta reiniciar la placa */
    }
}