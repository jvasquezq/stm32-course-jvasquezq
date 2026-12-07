#include "stm32f4xx_hal.h"

extern DMA_HandleTypeDef hdma_tim3_up;
extern TIM_HandleTypeDef htim3;


void SysTick_Handler(void)
{
    HAL_IncTick();
}

void DMA1_Stream2_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_tim3_up);
}
