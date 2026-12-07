/* ============================================================================
 * pantalla_oled.h - Pantalla OLED 128x64 (SSD1306) por I2C1 (PB8=SCL, PB9=SDA)
 * ============================================================================ */

#ifndef PANTALLA_OLED_H
#define PANTALLA_OLED_H

#include <stdint.h>
#include "stm32f4xx_hal.h"

/* Dimensiones de la pantalla en pixeles */
#define OLED_ANCHO              128U
#define OLED_ALTO               64U

/* Direccion I2C de 7 bits 0x3C, corrida 1 bit a la izquierda como pide HAL (0x78).
 * Si tu modulo tiene el puente en 0x3D, cambia el 0x3C por 0x3D. */
#define OLED_I2C_ADDR           (0x3CU << 1)

/* 0 para OLED 0.96" (controlador SSD1306); 2 si es OLED 1.3" (controlador SH1106) */
#define OLED_COL_OFFSET         0U

/* Rango del ADC de 12 bits del joystick (para ubicar la bolita) */
#define JOY_VAL_MIN             0
#define JOY_VAL_MAX             4095

/* Sentido de cada eje de la bolita. Si al mover la palanca la bolita va
 * al lado contrario, cambie el 0 por 1 (o el 1 por 0) del eje que falle. */
#define JOY_INVERTIR_X          1   /* 1: valores mayores de X mueven la bolita a la izquierda */
#define JOY_INVERTIR_Y          0   /* 1: valores mayores de Y suben la bolita; 0: la bajan */

/* Las 3 pantallas que se recorren con el boton SW o el comando 'oled' */
typedef enum
{
    MODO_JOYSTICK = 0,          /* Pantalla 1: sensor (joystick por ADC) */
    MODO_FECHA,                 /* Pantalla 2: RTC (fecha) */
    MODO_RGB                    /* Pantalla 3: elemento de salida (LED RGB) */
} ModoPantalla_t;

/* Todo lo que la OLED necesita para dibujar (lo llena app.c) */
typedef struct
{
    /* Barra superior (siempre visible): hora del RTC */
    uint8_t        hora;            /* 0 - 23 */
    uint8_t        minuto;          /* 0 - 59 */
    uint8_t        segundo;         /* 0 - 59 */
    ModoPantalla_t modo;            /* Pantalla que se esta mostrando */

    /* Pantalla 1: Joystick */
    int16_t        joy_x1;          /* Valor de VRX (0 - 4095) */
    int16_t        joy_y1;          /* Valor de VRY (0 - 4095) */
    uint32_t       fs_hz;           /* Frecuencia de muestreo del ADC */

    /* Pantalla 2: Fecha */
    uint8_t        dia;             /* 1 - 31 */
    uint8_t        mes;             /* 1 - 12 */
    uint16_t       anio;            /* ej. 2026 */
    uint8_t        rtc_ok;          /* 1 = el RTC responde por I2C */

    /* Pantalla 3: RGB */
    uint8_t        rgb_r;           /* 0 - 100 % */
    uint8_t        rgb_g;           /* 0 - 100 % */
    uint8_t        rgb_b;           /* 0 - 100 % */
    uint8_t        rgb_respirando;  /* 1 = modo respiracion con DMA, 0 = modo fijo */
} PantallaDatos_t;

/* Envia la secuencia de arranque del SSD1306 y deja la pantalla en negro.
 * Retorna HAL_OK si la OLED respondio por I2C. */
HAL_StatusTypeDef PantallaOLED_Init(I2C_HandleTypeDef *hi2c);

/* Dibuja la pantalla del modo activo en la RAM del MCU y la envia por I2C */
void PantallaOLED_Dibujar(const PantallaDatos_t *datos);

#endif /* PANTALLA_OLED_H */
