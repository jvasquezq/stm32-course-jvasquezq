/* ============================================================================
 * reloj_rtc.c - Controlador para RTC externo con bateria
 * Conectado por I2C1 en PB8 (SCL) y PB9 (SDA), direccion I2C = 0x68
 * ============================================================================ */

#include "reloj_rtc.h"
#include "bus_i2c1.h"

/* Direccion I2C de 7 bits (0x68) desplazada 1 bit a la izquierda como exige HAL (0xD0) */
#define RTC_EXT_ADDR_I2C     (0x68U << 1)

/* Direccion interna del primer registro de tiempo (Segundos) dentro del DS3231/DS1307 */
#define RTC_REG_SEGUNDOS     0x00U

/* Convierte un numero decimal normal (ej. 45) a formato BCD (0x45) para el chip RTC */
static uint8_t dec_a_bcd(uint8_t valor)
{
    return (uint8_t)(((valor / 10U) << 4) | (valor % 10U));
}

/* Convierte un byte en formato BCD del chip RTC (ej. 0x45) a decimal normal (45) */
static uint8_t bcd_a_dec(uint8_t valor_bcd)
{
    return (uint8_t)(((valor_bcd >> 4) * 10U) + (valor_bcd & 0x0FU));
}

/* Inicializa I2C1 y comprueba si el RTC externo responde en la direccion 0x68 */
uint8_t rtc_reloj_init(void)
{
    uint8_t reg_seg = 0U;

    /* 1. Asegura que el bus I2C1 (PB8/PB9) este encendido */
    bus_i2c1_init();

    /* 2. Verifica si el chip RTC externo responde en el bus I2C (timeout 100 ms) */
    if (HAL_I2C_IsDeviceReady(&hi2c1, RTC_EXT_ADDR_I2C, 3U, 100U) != HAL_OK)
    {
        return 0U; /* El chip no respondio (revisar cables SDA/SCL o alimentacion) */
    }

    /* 3. En el DS1307, el bit 7 del registro 0x00 es el bit CH (Clock Halt).
     *    Si esta en 1, el reloj esta detenido. Lo aseguramos en 0 sin borrar los segundos. */
    if (HAL_I2C_Mem_Read(&hi2c1, RTC_EXT_ADDR_I2C, RTC_REG_SEGUNDOS,
                         I2C_MEMADD_SIZE_8BIT, &reg_seg, 1U, 100U) == HAL_OK)
    {
        if ((reg_seg & 0x80U) != 0U)
        {
            reg_seg &= 0x7FU; /* Limpia el bit CH para que el oscilador externo empiece a contar */
            HAL_I2C_Mem_Write(&hi2c1, RTC_EXT_ADDR_I2C, RTC_REG_SEGUNDOS,
                              I2C_MEMADD_SIZE_8BIT, &reg_seg, 1U, 100U);
        }
    }

    /* NOTA: No escribimos una hora fija aqui para respetar la hora que guarda la pila */
    return 1U;
}

/* Escribe segundos, minutos y horas en los registros 0x00, 0x01 y 0x02 del RTC externo.
 * Retorna 1 si se escribio bien, 0 si los datos son invalidos o el I2C fallo. */
uint8_t rtc_reloj_set_hora(uint8_t horas, uint8_t minutos, uint8_t segundos)
{
    uint8_t buffer[3];

    if (horas > 23U || minutos > 59U || segundos > 59U)
    {
        return 0U; /* Hora invalida: no se escribe nada */
    }

    /* Prepara los 3 bytes en formato BCD (bit 7 de segundos en 0 = reloj activo,
     * bit 6 de horas en 0 = formato militar 24 horas) */
    buffer[0] = dec_a_bcd(segundos) & 0x7FU;
    buffer[1] = dec_a_bcd(minutos);
    buffer[2] = dec_a_bcd(horas) & 0x3FU;

    /* Escribe de golpe los 3 registros empezando en 0x00 */
    if (HAL_I2C_Mem_Write(&hi2c1, RTC_EXT_ADDR_I2C, RTC_REG_SEGUNDOS,
                          I2C_MEMADD_SIZE_8BIT, buffer, 3U, 100U) != HAL_OK)
    {
        return 0U; /* El chip no respondio */
    }
    return 1U;
}

/* Escribe dia, mes y ano en los registros 0x04, 0x05 y 0x06 del RTC externo.
 * Retorna 1 si se escribio bien, 0 si los datos son invalidos o el I2C fallo. */
uint8_t rtc_reloj_set_fecha(uint8_t dia, uint8_t mes, uint8_t anio)
{
    uint8_t buffer[3];

    if (dia < 1U || dia > 31U || mes < 1U || mes > 12U || anio > 99U)
    {
        return 0U; /* Fecha invalida: no se escribe nada */
    }

    /* Registro 0x04 = Dia del mes, 0x05 = Mes, 0x06 = Ano (00 a 99) */
    buffer[0] = dec_a_bcd(dia);
    buffer[1] = dec_a_bcd(mes);
    buffer[2] = dec_a_bcd(anio);

    /* Escribe de golpe los 3 registros empezando en 0x04 */
    if (HAL_I2C_Mem_Write(&hi2c1, RTC_EXT_ADDR_I2C, 0x04U,
                          I2C_MEMADD_SIZE_8BIT, buffer, 3U, 100U) != HAL_OK)
    {
        return 0U; /* El chip no respondio */
    }
    return 1U;
}

/* Lee de una sola rafaga los 7 registros de tiempo/fecha (0x00 a 0x06) del RTC externo.
 * Retorna 1 si la lectura fue correcta, 0 si fallo. */
uint8_t rtc_reloj_get(rtc_fecha_hora_t *datos)
{
    uint8_t raw[7] = {0};

    if (datos == NULL)
    {
        return 0U;
    }

    /* Lee 7 bytes consecutivos desde el registro 0x00:
     * raw[0] = Segundos, raw[1] = Minutos, raw[2] = Horas,
     * raw[3] = Dia semana, raw[4] = Dia mes, raw[5] = Mes, raw[6] = Ano */
    if (HAL_I2C_Mem_Read(&hi2c1, RTC_EXT_ADDR_I2C, RTC_REG_SEGUNDOS,
                         I2C_MEMADD_SIZE_8BIT, raw, 7U, 100U) != HAL_OK)
    {
        return 0U; /* El chip no respondio: no se tocan los datos anteriores */
    }

    /* Convierte cada byte desde BCD a decimal aplicando las mascaras de bits de control */
    datos->segundos = bcd_a_dec(raw[0] & 0x7FU); /* Ignora bit 7 (CH) */
    datos->minutos  = bcd_a_dec(raw[1] & 0x7FU);
    datos->horas    = bcd_a_dec(raw[2] & 0x3FU); /* Modo 24h: bits 5..0 */
    datos->dia      = bcd_a_dec(raw[4] & 0x3FU);
    datos->mes      = bcd_a_dec(raw[5] & 0x1FU); /* Ignora bit 7 (Century) */
    datos->anio     = bcd_a_dec(raw[6]);
    return 1U;
}