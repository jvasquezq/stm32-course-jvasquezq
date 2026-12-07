#include "stm32f4xx_hal.h"

extern TIM_HandleTypeDef htim3;

void SysTick_Handler(void)
{
    HAL_IncTick();
}

