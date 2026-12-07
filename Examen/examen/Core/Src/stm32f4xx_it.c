/* ============================================================================
 * stm32f4xx_it.c - Manejadores de interrupcion (ISR) del programa
 *
 * Para que sirve este codigo:
 *   Cuando un periferico pide una interrupcion, el procesador salta a la
 *   funcion de este archivo cuyo nombre coincide con la tabla de vectores
 *   (startup_stm32f411xx.S). Cada funcion solo le pasa el trabajo a HAL,
 *   que limpia las banderas y llama al "callback" correspondiente del modulo.
 * ============================================================================ */

#include "stm32f4xx_hal.h"
#include "led_estado.h"      /* htim4_led */
#include "led_rgb_pwm.h"     /* hdma_tim3_up */
#include "uart_comandos.h"   /* huart2, hdma_usart2_rx, hdma_usart2_tx */
#include "joystick_adc.h"    /* hdma_adc1, JOY_SW_PIN */

/* Cuenta 1 ms para HAL_GetTick() y HAL_Delay() */
void SysTick_Handler(void)
{
    HAL_IncTick();
}

/* TIM4: desborde cada 250 ms -> parpadeo del LED de estado */
void TIM4_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim4_led);
}

/* DMA1 Stream2: rafaga TIM3_UP -> CCR1..CCR4 (respiracion del LED RGB) */
void DMA1_Stream2_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_tim3_up);
}

/* DMA1 Stream5: recepcion de la UART (mitad / buffer completo) */
void DMA1_Stream5_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_rx);
}

/* DMA1 Stream6: transmision de la UART terminada */
void DMA1_Stream6_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_usart2_tx);
}

/* USART2: linea en silencio (IDLE), fin de transmision y errores */
void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart2);
}

/* DMA2 Stream0: el ADC lleno la mitad o todo el buffer de muestras */
void DMA2_Stream0_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_adc1);
}

/* EXTI linea 0: boton SW del joystick (PB0) */
void EXTI0_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(JOY_SW_PIN);
}
