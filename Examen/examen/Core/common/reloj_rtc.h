#ifndef RELOJ_RTC_H
#define RELOJ_RTC_H

#include "stm32f4xx_hal.h"

/* Estructura para transportar hora y fecha entre el RTC externo y el sistema */
typedef struct {
    uint8_t horas;      /* Formato 24 horas: 0 a 23 */
    uint8_t minutos;    /* 0 a 59 */
    uint8_t segundos;   /* 0 a 59 */
    uint8_t dia;        /* Dia del mes: 1 a 31 */
    uint8_t mes;        /* Mes del ano: 1 a 12 */
    uint8_t anio;       /* Ultimos dos digitos del ano: 0 a 99 (ej. 26 para 2026) */
} rtc_fecha_hora_t;

/* Inicializa el bus I2C1 y verifica comunicacion con el RTC externo (0x68).
 * Retorna 1 si el chip RTC respondio en el bus I2C, o 0 si no esta conectado. */
uint8_t rtc_reloj_init(void);

/* Escribe una nueva hora en el RTC externo (llamada por comando UART). Retorna 1 = ok */
uint8_t rtc_reloj_set_hora(uint8_t horas, uint8_t minutos, uint8_t segundos);

/* Escribe una nueva fecha en el RTC externo (llamada por comando UART). Retorna 1 = ok */
uint8_t rtc_reloj_set_fecha(uint8_t dia, uint8_t mes, uint8_t anio);

/* Lee la hora y fecha actuales desde el RTC externo por I2C. Retorna 1 = ok */
uint8_t rtc_reloj_get(rtc_fecha_hora_t *datos);

#endif /* RELOJ_RTC_H */