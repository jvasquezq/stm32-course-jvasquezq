/* ============================================================================
 * bus_i2c1.h - Bus I2C1 compartido (PB8 = SCL, PB9 = SDA) por el RTC y la OLED
 * ============================================================================ */

#ifndef BUS_I2C1_H
#define BUS_I2C1_H

#include "stm32f4xx_hal.h"

/* Manejador global de I2C1 compartido entre el RTC externo (0x68) y la OLED (0x3C) */
extern I2C_HandleTypeDef hi2c1;

/* Libera el bus si quedo trabado y arranca el I2C1 a 100 kHz (solo la primera vez) */
void bus_i2c1_init(void);

/* Busca dispositivos en el bus. Retorna cuantos encontro */
uint8_t bus_i2c1_escanear(uint8_t *lista, uint8_t max);

/* Lee el nivel de las lineas: 1 = libre (alto), 0 = sostenida en bajo */
uint8_t bus_i2c1_leer_scl(void);
uint8_t bus_i2c1_leer_sda(void);

#endif /* BUS_I2C1_H */
