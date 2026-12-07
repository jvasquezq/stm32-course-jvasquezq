#include "pantalla_oled.h"
#include <stdio.h>
#include <string.h>

#define OLED_PAGES              (OLED_ALTO / 8U)
#define OLED_FB_SIZE            (OLED_ANCHO * OLED_PAGES)
#define OLED_I2C_TIMEOUT_MS     100U
#define FUENTE_ANCHO_PX         6U

/* Diseno de pantallas */
#define ENCABEZADO_Y            2U
#define LINEA_DIVISORA_Y        11U

#define JOY_CAJA_X              76U
#define JOY_CAJA_Y              15U
#define JOY_CAJA_TAM            47U
#define JOY_BOLA_RADIO          3U

#define RGB_BARRA_X             40U
#define RGB_BARRA_ANCHO         86U
#define RGB_BARRA_ALTO          8U

static I2C_HandleTypeDef *oled_i2c = NULL;
static uint8_t oled_fb[OLED_FB_SIZE];

/* ============================================================================
 * DRIVER I2C INTERNO (SSD1306 / SH1106)
 * ============================================================================ */

static HAL_StatusTypeDef oled_cmd(uint8_t cmd)
{
    if (oled_i2c == NULL)
    {
        return HAL_ERROR;
    }
    return HAL_I2C_Mem_Write(oled_i2c, OLED_I2C_ADDR, 0x00U,
                             I2C_MEMADD_SIZE_8BIT, &cmd, 1U, OLED_I2C_TIMEOUT_MS);
}

static void oled_limpiar(void)
{
    memset(oled_fb, 0, sizeof(oled_fb));
}

static void oled_actualizar(void)
{
    if (oled_i2c == NULL)
    {
        return;
    }

    for (uint8_t page = 0U; page < OLED_PAGES; page++)
    {
        (void)oled_cmd((uint8_t)(0xB0U + page));
        (void)oled_cmd((uint8_t)(0x00U + OLED_COL_OFFSET));
        (void)oled_cmd(0x10U);
        (void)HAL_I2C_Mem_Write(oled_i2c, OLED_I2C_ADDR, 0x40U,
                                I2C_MEMADD_SIZE_8BIT,
                                &oled_fb[(uint32_t)page * OLED_ANCHO],
                                OLED_ANCHO, OLED_I2C_TIMEOUT_MS);
    }
}

/* ============================================================================
 * PRIMITIVAS GRAFICAS EN FRAMEBUFFER
 * ============================================================================ */

static void oled_pixel(uint8_t x, uint8_t y, uint8_t encendido)
{
    if ((x >= OLED_ANCHO) || (y >= OLED_ALTO))
    {
        return;
    }

    uint16_t idx = (uint16_t)x + (uint16_t)((y / 8U) * OLED_ANCHO);
    uint8_t mask = (uint8_t)(1U << (y & 7U));

    if (encendido != 0U)
    {
        oled_fb[idx] |= mask;
    }
    else
    {
        oled_fb[idx] &= (uint8_t)(~mask);
    }
}

static void oled_linea_h(uint8_t x, uint8_t y, uint8_t ancho)
{
    for (uint8_t i = 0U; i < ancho; i++)
    {
        oled_pixel((uint8_t)(x + i), y, 1U);
    }
}

static void oled_rectangulo(uint8_t x, uint8_t y, uint8_t ancho, uint8_t alto)
{
    if ((ancho == 0U) || (alto == 0U))
    {
        return;
    }

    for (uint8_t i = 0U; i < ancho; i++)
    {
        oled_pixel((uint8_t)(x + i), y, 1U);
        oled_pixel((uint8_t)(x + i), (uint8_t)(y + alto - 1U), 1U);
    }
    for (uint8_t j = 0U; j < alto; j++)
    {
        oled_pixel(x, (uint8_t)(y + j), 1U);
        oled_pixel((uint8_t)(x + ancho - 1U), (uint8_t)(y + j), 1U);
    }
}

static void oled_rectangulo_lleno(uint8_t x, uint8_t y, uint8_t ancho, uint8_t alto)
{
    for (uint8_t j = 0U; j < alto; j++)
    {
        for (uint8_t i = 0U; i < ancho; i++)
        {
            oled_pixel((uint8_t)(x + i), (uint8_t)(y + j), 1U);
        }
    }
}

static void oled_circulo_lleno(int16_t cx, int16_t cy, int16_t radio)
{
    int16_t r2 = (int16_t)(radio * radio);
    for (int16_t dy = (int16_t)(-radio); dy <= radio; dy++)
    {
        for (int16_t dx = (int16_t)(-radio); dx <= radio; dx++)
        {
            if (((dx * dx) + (dy * dy)) <= r2)
            {
                int16_t px = (int16_t)(cx + dx);
                int16_t py = (int16_t)(cy + dy);
                if ((px >= 0) && (px < (int16_t)OLED_ANCHO) &&
                    (py >= 0) && (py < (int16_t)OLED_ALTO))
                {
                    oled_pixel((uint8_t)px, (uint8_t)py, 1U);
                }
            }
        }
    }
}

/* ============================================================================
 * FUENTE 5x7 PROPIA (COLUMNAS DE 7 BITS, BIT 0 = FILA SUPERIOR)
 * ============================================================================ */

static void obtener_glifo(uint8_t c, uint8_t out[5])
{
    static const uint8_t vacio[5] = { 0x00, 0x00, 0x00, 0x00, 0x00 };
    const uint8_t *src = vacio;

    static const uint8_t g_colon[5]   = { 0x00, 0x00, 0x24, 0x00, 0x00 };
    static const uint8_t g_pct[5]     = { 0x23, 0x13, 0x08, 0x64, 0x62 };
    static const uint8_t g_minus[5]   = { 0x00, 0x08, 0x08, 0x08, 0x00 };
    static const uint8_t g_ntilde[5]  = { 0x7A, 0x09, 0x09, 0x0A, 0x71 };

    static const uint8_t g_dig[10][5] = {
        { 0x3E, 0x41, 0x41, 0x41, 0x3E }, /* 0 */
        { 0x00, 0x42, 0x7F, 0x40, 0x00 }, /* 1 */
        { 0x62, 0x51, 0x49, 0x49, 0x46 }, /* 2 */
        { 0x22, 0x41, 0x49, 0x49, 0x36 }, /* 3 */
        { 0x18, 0x14, 0x12, 0x7F, 0x10 }, /* 4 */
        { 0x27, 0x45, 0x45, 0x45, 0x39 }, /* 5 */
        { 0x3E, 0x45, 0x45, 0x45, 0x38 }, /* 6 */
        { 0x01, 0x71, 0x09, 0x05, 0x03 }, /* 7 */
        { 0x36, 0x49, 0x49, 0x49, 0x36 }, /* 8 */
        { 0x06, 0x49, 0x49, 0x49, 0x3E }  /* 9 */
    };

    static const uint8_t g_A[5] = { 0x7E, 0x09, 0x09, 0x09, 0x7E };
    static const uint8_t g_B[5] = { 0x7F, 0x49, 0x49, 0x49, 0x36 };
    static const uint8_t g_D[5] = { 0x7F, 0x41, 0x41, 0x41, 0x3E };
    static const uint8_t g_F[5] = { 0x7F, 0x09, 0x09, 0x09, 0x01 };
    static const uint8_t g_G[5] = { 0x3E, 0x41, 0x41, 0x49, 0x3A };
    static const uint8_t g_J[5] = { 0x20, 0x40, 0x41, 0x3F, 0x01 };
    static const uint8_t g_M[5] = { 0x7F, 0x02, 0x04, 0x02, 0x7F };
    static const uint8_t g_P[5] = { 0x7F, 0x09, 0x09, 0x09, 0x06 };
    static const uint8_t g_R[5] = { 0x7F, 0x09, 0x09, 0x19, 0x66 };
    static const uint8_t g_X[5] = { 0x63, 0x14, 0x08, 0x14, 0x63 };
    static const uint8_t g_Y[5] = { 0x03, 0x04, 0x78, 0x04, 0x03 };

    static const uint8_t g_a[5] = { 0x20, 0x54, 0x54, 0x54, 0x78 };
    static const uint8_t g_c[5] = { 0x38, 0x44, 0x44, 0x44, 0x00 };
    static const uint8_t g_d[5] = { 0x38, 0x44, 0x44, 0x44, 0x7F };
    static const uint8_t g_e[5] = { 0x38, 0x54, 0x54, 0x54, 0x18 };
    static const uint8_t g_h[5] = { 0x7F, 0x04, 0x04, 0x04, 0x78 };
    static const uint8_t g_i[5] = { 0x00, 0x44, 0x7D, 0x40, 0x00 };
    static const uint8_t g_k[5] = { 0x7F, 0x10, 0x28, 0x44, 0x00 };
    static const uint8_t g_m[5] = { 0x7C, 0x04, 0x7C, 0x04, 0x7C };
    static const uint8_t g_n[5] = { 0x7C, 0x04, 0x04, 0x04, 0x78 };
    static const uint8_t g_o[5] = { 0x38, 0x44, 0x44, 0x44, 0x38 };
    static const uint8_t g_r[5] = { 0x7C, 0x08, 0x04, 0x04, 0x04 };
    static const uint8_t g_s[5] = { 0x48, 0x54, 0x54, 0x54, 0x24 };
    static const uint8_t g_t[5] = { 0x04, 0x3F, 0x44, 0x44, 0x00 };
    static const uint8_t g_y[5] = { 0x0C, 0x50, 0x50, 0x50, 0x3C };

    if ((c >= '0') && (c <= '9'))
    {
        src = g_dig[c - '0'];
    }
    else
    {
        switch (c)
        {
            case ':':  src = g_colon;  break;
            case '%':  src = g_pct;    break;
            case '-':  src = g_minus;  break;
            case 0xF1: src = g_ntilde; break; /* ñ */
            case 'A':  src = g_A;      break;
            case 'B':  src = g_B;      break;
            case 'D':  src = g_D;      break;
            case 'F':  src = g_F;      break;
            case 'G':  src = g_G;      break;
            case 'J':  src = g_J;      break;
            case 'M':  src = g_M;      break;
            case 'P':  src = g_P;      break;
            case 'R':  src = g_R;      break;
            case 'X':  src = g_X;      break;
            case 'Y':  src = g_Y;      break;
            case 'a':  src = g_a;      break;
            case 'c':  src = g_c;      break;
            case 'd':  src = g_d;      break;
            case 'e':  src = g_e;      break;
            case 'h':  src = g_h;      break;
            case 'i':  src = g_i;      break;
            case 'k':  src = g_k;      break;
            case 'm':  src = g_m;      break;
            case 'n':  src = g_n;      break;
            case 'o':  src = g_o;      break;
            case 'r':  src = g_r;      break;
            case 's':  src = g_s;      break;
            case 't':  src = g_t;      break;
            case 'y':  src = g_y;      break;
            default:   src = vacio;    break;
        }
    }

    memcpy(out, src, 5U);
}

static void oled_texto(uint8_t x, uint8_t y, const char *txt)
{
    uint8_t cx = x;
    uint8_t glifo[5];

    while (*txt != '\0')
    {
        uint8_t ch = (uint8_t)(*txt);

        /* Soporta 'ñ' codificada en UTF-8 (0xC3 0xB1) */
        if ((ch == 0xC3U) && ((uint8_t)txt[1] == 0xB1U))
        {
            ch = 0xF1U;
            txt++;
        }

        obtener_glifo(ch, glifo);

        for (uint8_t col = 0U; col < 5U; col++)
        {
            uint8_t bits = glifo[col];
            for (uint8_t row = 0U; row < 7U; row++)
            {
                if ((bits & (uint8_t)(1U << row)) != 0U)
                {
                    oled_pixel((uint8_t)(cx + col), (uint8_t)(y + row), 1U);
                }
            }
        }

        cx = (uint8_t)(cx + FUENTE_ANCHO_PX);
        if (cx >= OLED_ANCHO)
        {
            break;
        }
        txt++;
    }
}

/* ============================================================================
 * LOGICA DE LAS 3 PANTALLAS
 * ============================================================================ */

static int32_t limitar_rango(int32_t val, int32_t min_v, int32_t max_v)
{
    if (val < min_v) return min_v;
    if (val > max_v) return max_v;
    return val;
}

static const char *obtener_nombre_modo(ModoPantalla_t modo)
{
    switch (modo)
    {
        case MODO_JOYSTICK: return "Joystick";
        case MODO_FECHA:    return "Fecha";
        case MODO_RGB:      return "RGB";
        default:            return "";
    }
}

/* Franja superior: HH:MM:SS a la izquierda, modo a la derecha, linea debajo */
static void dibujar_encabezado(const PantallaDatos_t *datos)
{
    char buf_hora[16];
    const char *nombre_modo = obtener_nombre_modo(datos->modo);
    uint8_t ancho_modo = (uint8_t)(strlen(nombre_modo) * FUENTE_ANCHO_PX);
    uint8_t x_modo = (ancho_modo < OLED_ANCHO) ? (uint8_t)(OLED_ANCHO - ancho_modo) : 0U;

    snprintf(buf_hora, sizeof(buf_hora), "%02u:%02u:%02u",
             (unsigned int)datos->hora,
             (unsigned int)datos->minuto,
             (unsigned int)datos->segundo);

    oled_texto(0U, ENCABEZADO_Y, buf_hora);
    oled_texto(x_modo, ENCABEZADO_Y, nombre_modo);
    oled_linea_h(0U, LINEA_DIVISORA_Y, OLED_ANCHO);
}

/* Pantalla 1: X1/Y1 a la izquierda, cuadrado con bolita movil a la derecha */
static void dibujar_modo_joystick(const PantallaDatos_t *datos)
{
    char buf[20];

    snprintf(buf, sizeof(buf), "X1:%d", (int)datos->joy_x1);
    oled_texto(2U, 24U, buf);

    snprintf(buf, sizeof(buf), "Y1:%d", (int)datos->joy_y1);
    oled_texto(2U, 42U, buf);

    oled_rectangulo(JOY_CAJA_X, JOY_CAJA_Y, JOY_CAJA_TAM, JOY_CAJA_TAM);

    int32_t x_min = (int32_t)JOY_CAJA_X + (int32_t)JOY_BOLA_RADIO + 2;
    int32_t x_max = (int32_t)JOY_CAJA_X + (int32_t)JOY_CAJA_TAM - (int32_t)JOY_BOLA_RADIO - 3;
    int32_t y_min = (int32_t)JOY_CAJA_Y + (int32_t)JOY_BOLA_RADIO + 2;
    int32_t y_max = (int32_t)JOY_CAJA_Y + (int32_t)JOY_CAJA_TAM - (int32_t)JOY_BOLA_RADIO - 3;

    int32_t rango = (int32_t)JOY_VAL_MAX - (int32_t)JOY_VAL_MIN;
    int32_t x_val = limitar_rango(datos->joy_x1, JOY_VAL_MIN, JOY_VAL_MAX);
    int32_t y_val = limitar_rango(datos->joy_y1, JOY_VAL_MIN, JOY_VAL_MAX);

    int16_t bola_x = (int16_t)((x_min + x_max) / 2);
    int16_t bola_y = (int16_t)((y_min + y_max) / 2);

    if (rango > 0)
    {
        bola_x = (int16_t)(x_min + ((x_val - JOY_VAL_MIN) * (x_max - x_min)) / rango);
#if JOY_INVERTIR_Y
        bola_y = (int16_t)(y_max - ((y_val - JOY_VAL_MIN) * (y_max - y_min)) / rango);
#else
        bola_y = (int16_t)(y_min + ((y_val - JOY_VAL_MIN) * (y_max - y_min)) / rango);
#endif
    }

    oled_circulo_lleno(bola_x, bola_y, (int16_t)JOY_BOLA_RADIO);
}

/* Pantalla 2: Dia, Mes y Año en el lado izquierdo */
static void dibujar_modo_fecha(const PantallaDatos_t *datos)
{
    char buf[24];

    snprintf(buf, sizeof(buf), "Dia: %02u", (unsigned int)datos->dia);
    oled_texto(2U, 18U, buf);

    snprintf(buf, sizeof(buf), "Mes: %02u", (unsigned int)datos->mes);
    oled_texto(2U, 33U, buf);

    snprintf(buf, sizeof(buf), "A\xC3\xB1o: %04u", (unsigned int)datos->anio);
    oled_texto(2U, 48U, buf);
}

static void dibujar_barra_rgb(uint8_t y, char canal, uint8_t porcentaje)
{
    char buf[12];
    uint8_t pct = (uint8_t)limitar_rango(porcentaje, 0, 100);

    snprintf(buf, sizeof(buf), "%c:%3u%%", canal, (unsigned int)pct);
    oled_texto(0U, y, buf);

    oled_rectangulo(RGB_BARRA_X, y, RGB_BARRA_ANCHO, RGB_BARRA_ALTO);

    uint8_t ancho_interno = (uint8_t)(RGB_BARRA_ANCHO - 2U);
    uint8_t ancho_lleno = (uint8_t)(((uint16_t)pct * ancho_interno) / 100U);

    if (ancho_lleno > 0U)
    {
        oled_rectangulo_lleno((uint8_t)(RGB_BARRA_X + 1U),
                              (uint8_t)(y + 1U),
                              ancho_lleno,
                              (uint8_t)(RGB_BARRA_ALTO - 2U));
    }
}

/* Pantalla 3: Barras R, G, B (0-100%) y Periodo del LED abajo */
static void dibujar_modo_rgb(const PantallaDatos_t *datos)
{
    char buf[32];

    dibujar_barra_rgb(15U, 'R', datos->rgb_r);
    dibujar_barra_rgb(27U, 'G', datos->rgb_g);
    dibujar_barra_rgb(39U, 'B', datos->rgb_b);

    snprintf(buf, sizeof(buf), "Periodo: %lu ms", (unsigned long)datos->led_periodo_ms);
    oled_texto(0U, 53U, buf);
}

/* ============================================================================
 * API PUBLICA
 * ============================================================================ */

HAL_StatusTypeDef PantallaOLED_Init(I2C_HandleTypeDef *hi2c)
{
    static const uint8_t init_cmds[] = {
        0xAEU,        /* Display OFF */
        0xD5U, 0x80U, /* Clock divide */
        0xA8U, 0x3FU, /* Multiplex 64 */
        0xD3U, 0x00U, /* Display offset 0 */
        0x40U,        /* Start line 0 */
        0x8DU, 0x14U, /* Charge pump ON */
        0x20U, 0x02U, /* Page addressing mode */
        0xA1U,        /* Segment remap */
        0xC8U,        /* COM scan dec */
        0xDAU, 0x12U, /* COM pins 128x64 */
        0x81U, 0xCFU, /* Contraste */
        0xD9U, 0xF1U, /* Pre-charge */
        0xDBU, 0x40U, /* VCOMH */
        0xA4U,        /* Mostrar RAM */
        0xA6U,        /* Display normal */
        0xAFU         /* Display ON */
    };

    if (hi2c == NULL)
    {
        return HAL_ERROR;
    }

    oled_i2c = hi2c;
    HAL_Delay(100U);

    for (size_t i = 0U; i < sizeof(init_cmds); i++)
    {
        HAL_StatusTypeDef st = oled_cmd(init_cmds[i]);
        if (st != HAL_OK)
        {
            return st;
        }
    }

    oled_limpiar();
    oled_actualizar();
    return HAL_OK;
}

void PantallaOLED_Dibujar(const PantallaDatos_t *datos)
{
    if (datos == NULL)
    {
        return;
    }

    oled_limpiar();
    dibujar_encabezado(datos);

    switch (datos->modo)
    {
        case MODO_JOYSTICK:
            dibujar_modo_joystick(datos);
            break;

        case MODO_FECHA:
            dibujar_modo_fecha(datos);
            break;

        case MODO_RGB:
            dibujar_modo_rgb(datos);
            break;

        default:
            break;
    }

    oled_actualizar();
}