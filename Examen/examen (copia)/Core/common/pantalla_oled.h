#ifndef PANTALLA_OLED_H
#define PANTALLA_OLED_H

#include <stdint.h>
#include "stm32f4xx_hal.h"

/* Dimensiones de la pantalla OLED */
#define OLED_ANCHO              128U
#define OLED_ALTO               64U

/* Direccion I2C (0x3C << 1 = 0x78; cambia a 0x3D si tu modulo usa esa direccion) */
#define OLED_I2C_ADDR           (0x3CU << 1)

/* 0 para OLED 0.96" (SSD1306); cambia a 2 si usas OLED 1.3" (SH1106) */
#define OLED_COL_OFFSET         0U

/* Rango de entrada del joystick (ajusta segun tu ADC o escala) */
#define JOY_VAL_MIN             0
#define JOY_VAL_MAX             4095

/* 1: valores mayores de Y suben la bolita; 0: valores mayores la bajan */
#define JOY_INVERTIR_Y          1

typedef enum
{
    MODO_JOYSTICK = 0,
    MODO_FECHA,
    MODO_RGB
} ModoPantalla_t;

typedef struct
{
    /* Barra superior comun */
    uint8_t        hora;            /* 0 - 23 */
    uint8_t        minuto;          /* 0 - 59 */
    uint8_t        segundo;         /* 0 - 59 */
    ModoPantalla_t modo;

    /* Pantalla 1: Joystick */
    int16_t        joy_x1;
    int16_t        joy_y1;

    /* Pantalla 2: Fecha */
    uint8_t        dia;             /* 1 - 31 */
    uint8_t        mes;             /* 1 - 12 */
    uint16_t       anio;            /* ej. 2026 */

    /* Pantalla 3: RGB */
    uint8_t        rgb_r;           /* 0 - 100 % */
    uint8_t        rgb_g;           /* 0 - 100 % */
    uint8_t        rgb_b;           /* 0 - 100 % */
    uint32_t       led_periodo_ms;  /* Periodo del LED en ms */
} PantallaDatos_t;

/**
 * @brief Inicializa la pantalla OLED usando el bus I2C indicado (ej. &hi2c1).
 */
HAL_StatusTypeDef PantallaOLED_Init(I2C_HandleTypeDef *hi2c);

/**
 * @brief Dibuja la pantalla correspondiente al modo activo y la envia por I2C.
 */
void PantallaOLED_Dibujar(const PantallaDatos_t *datos);

#endif /* PANTALLA_OLED_H */