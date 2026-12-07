#ifndef BUS_I2C1_H
#define BUS_I2C1_H

#include "stm32f4xx_hal.h"

/* Manejador global de I2C1 compartido entre el RTC externo (0x68) y la OLED (0x3C) */
extern I2C_HandleTypeDef hi2c1;

/* Configura los pines PB8 (SCL) y PB9 (SDA) y arranca el periferico I2C1 a 100 kHz */
void bus_i2c1_init(void);

#endif /* BUS_I2C1_H */