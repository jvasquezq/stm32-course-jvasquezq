/* ============================================================================
 * pantalla_oled.c - Driver de la pantalla OLED 128x64 (SSD1306) por I2C1
 *
 * Para que sirve este codigo (punto 8 del examen):
 *   Muestra en la OLED la informacion del RTC, del sensor asignado (joystick)
 *   y del elemento de salida (LED RGB), repartida en 3 pantallas:
 *     - Barra superior (siempre): hora HH:MM:SS del RTC + nombre de la pantalla.
 *     - Pantalla 1 "Joystick": valores X y Y del ADC, frecuencia de muestreo y
 *       un cuadro con una bolita que se mueve igual que la palanca.
 *     - Pantalla 2 "Fecha": dia, mes y ano del RTC, y si el RTC responde.
 *     - Pantalla 3 "RGB": barras con el % de brillo de R, G y B y el modo
 *       (fijo o respiracion).
 *   Se cambia de pantalla con el boton SW del joystick o el comando 'oled'.
 *
 * Hardware:
 *   - PB8 = SCL, PB9 = SDA (I2C1, AF4), compartido con el RTC externo.
 *   - Direccion I2C de la OLED: 0x3C.
 *
 * Como funciona:
 *   1. Toda la imagen se dibuja primero en un arreglo en RAM (oled_fb, el
 *      "framebuffer") de 128 x 64 bits = 1024 bytes.
 *   2. La pantalla esta dividida en 8 "paginas" horizontales de 8 pixeles de
 *      alto. Cada byte del framebuffer es una columna de 8 pixeles de una
 *      pagina: el bit 0 es el pixel de arriba y el bit 7 el de abajo.
 *   3. oled_actualizar() envia las 8 paginas por I2C. Antes de cada envio se
 *      manda el "byte de control": 0x00 = lo que sigue son comandos,
 *      0x40 = lo que sigue son datos (pixeles).
 *   El I2C se usa en modo bloqueante (el examen dice que el I2C no requiere
 *   interrupciones ni DMA). Por eso app.c solo redibuja cada 200 ms.
 * ============================================================================ */

#include "pantalla_oled.h"
#include <stdio.h>      /* snprintf: convierte numeros a texto */
#include <string.h>     /* memset, memcpy, strlen */

/* ---------------------- Constantes del driver ---------------------- */
#define OLED_PAGINAS            (OLED_ALTO / 8U)              /* 64 / 8 = 8 paginas */
#define OLED_FB_TAM             (OLED_ANCHO * OLED_PAGINAS)   /* 128 * 8 = 1024 bytes */
#define OLED_I2C_TIMEOUT_MS     100U                          /* Espera maxima por transferencia */
#define OLED_CTRL_COMANDO       0x00U                         /* Byte de control: comando */
#define OLED_CTRL_DATOS         0x40U                         /* Byte de control: datos de pixeles */
#define FUENTE_ANCHO_PX         6U                            /* 5 columnas de letra + 1 de espacio */

/* ---------------------- Posiciones del dibujo ---------------------- */
#define ENCABEZADO_Y            2U      /* Fila del texto de la barra superior */
#define LINEA_DIVISORA_Y        11U     /* Linea que separa la barra superior */

#define JOY_CAJA_X              76U     /* Esquina izquierda del cuadro del joystick */
#define JOY_CAJA_Y              16U     /* Esquina superior del cuadro (fila 16 = inicio de la zona azul) */
#define JOY_CAJA_TAM            47U     /* Lado del cuadro en pixeles */
#define JOY_BOLA_RADIO          3U      /* Radio de la bolita */

#define RGB_BARRA_X             40U     /* Donde empiezan las barras de brillo */
#define RGB_BARRA_ANCHO         86U     /* Largo de cada barra */
#define RGB_BARRA_ALTO          8U      /* Alto de cada barra */

/* ---------------------- Variables privadas ---------------------- */
static I2C_HandleTypeDef *oled_i2c = NULL;  /* Bus I2C que se uso en PantallaOLED_Init */
static uint8_t oled_fb[OLED_FB_TAM];        /* Framebuffer: la imagen completa en RAM */

/* ============================================================================
 * 1. COMUNICACION I2C CON EL SSD1306
 * ============================================================================ */

/* Envia un solo comando al controlador SSD1306 */
static HAL_StatusTypeDef oled_cmd(uint8_t cmd)
{
    if (oled_i2c == NULL)                       /* Aun no se inicializo la pantalla */
    {
        return HAL_ERROR;
    }
    /* Escribe: [direccion 0x78] [control 0x00 = comando] [cmd] */
    return HAL_I2C_Mem_Write(oled_i2c, OLED_I2C_ADDR, OLED_CTRL_COMANDO,
                             I2C_MEMADD_SIZE_8BIT, &cmd, 1U, OLED_I2C_TIMEOUT_MS);
}

/* Borra la imagen en RAM (todos los pixeles apagados) */
static void oled_limpiar(void)
{
    memset(oled_fb, 0, sizeof(oled_fb));
}

/* Copia el framebuffer completo a la pantalla, pagina por pagina */
static void oled_actualizar(void)
{
    if (oled_i2c == NULL)
    {
        return;
    }

    for (uint8_t pagina = 0U; pagina < OLED_PAGINAS; pagina++)
    {
        (void)oled_cmd((uint8_t)(0xB0U + pagina));          /* Selecciona la pagina 0..7 */
        (void)oled_cmd((uint8_t)(0x00U + OLED_COL_OFFSET)); /* Columna inicial, nibble bajo */
        (void)oled_cmd(0x10U);                              /* Columna inicial, nibble alto */

        /* Envia las 128 columnas (128 bytes) de esta pagina */
        (void)HAL_I2C_Mem_Write(oled_i2c, OLED_I2C_ADDR, OLED_CTRL_DATOS,
                                I2C_MEMADD_SIZE_8BIT,
                                &oled_fb[(uint32_t)pagina * OLED_ANCHO],
                                OLED_ANCHO, OLED_I2C_TIMEOUT_MS);
    }
}

/* ============================================================================
 * 2. FIGURAS BASICAS (se dibujan en el framebuffer, no en la pantalla)
 * ============================================================================ */

/* Enciende o apaga un pixel en la posicion (x, y) */
static void oled_pixel(uint8_t x, uint8_t y, uint8_t encendido)
{
    uint16_t indice;
    uint8_t mascara;

    if ((x >= OLED_ANCHO) || (y >= OLED_ALTO))  /* Fuera de la pantalla: se ignora */
    {
        return;
    }

    indice  = (uint16_t)x + (uint16_t)((y / 8U) * OLED_ANCHO); /* Byte: columna x de la pagina y/8 */
    mascara = (uint8_t)(1U << (y & 7U));                       /* Bit dentro del byte: y % 8 */

    if (encendido != 0U)
    {
        oled_fb[indice] |= mascara;             /* Pone el bit en 1 (pixel encendido) */
    }
    else
    {
        oled_fb[indice] &= (uint8_t)(~mascara); /* Pone el bit en 0 (pixel apagado) */
    }
}

/* Linea horizontal desde (x, y) de 'ancho' pixeles */
static void oled_linea_h(uint8_t x, uint8_t y, uint8_t ancho)
{
    for (uint8_t i = 0U; i < ancho; i++)
    {
        oled_pixel((uint8_t)(x + i), y, 1U);
    }
}

/* Contorno de un rectangulo */
static void oled_rectangulo(uint8_t x, uint8_t y, uint8_t ancho, uint8_t alto)
{
    if ((ancho == 0U) || (alto == 0U))
    {
        return;
    }

    for (uint8_t i = 0U; i < ancho; i++)        /* Lados de arriba y de abajo */
    {
        oled_pixel((uint8_t)(x + i), y, 1U);
        oled_pixel((uint8_t)(x + i), (uint8_t)(y + alto - 1U), 1U);
    }
    for (uint8_t j = 0U; j < alto; j++)         /* Lados izquierdo y derecho */
    {
        oled_pixel(x, (uint8_t)(y + j), 1U);
        oled_pixel((uint8_t)(x + ancho - 1U), (uint8_t)(y + j), 1U);
    }
}

/* Rectangulo relleno (se usa para las barras de brillo) */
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

/* Circulo relleno: enciende los pixeles que cumplen dx^2 + dy^2 <= r^2 */
static void oled_circulo_lleno(int16_t cx, int16_t cy, int16_t radio)
{
    int16_t r2 = (int16_t)(radio * radio);

    for (int16_t dy = (int16_t)(-radio); dy <= radio; dy++)
    {
        for (int16_t dx = (int16_t)(-radio); dx <= radio; dx++)
        {
            if (((dx * dx) + (dy * dy)) <= r2)  /* El punto esta dentro del circulo */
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
 * 3. FUENTE DE LETRAS 5x7
 *    Cada letra son 5 bytes (5 columnas). En cada byte, el bit 0 es la fila de
 *    arriba y el bit 6 la de abajo. Solo estan las letras que se usan.
 * ============================================================================ */

/* Copia en 'out' los 5 bytes de la letra 'c' (si no existe, queda en blanco) */
static void obtener_glifo(uint8_t c, uint8_t out[5])
{
    static const uint8_t vacio[5]    = { 0x00, 0x00, 0x00, 0x00, 0x00 }; /* Espacio */
    static const uint8_t g_colon[5]  = { 0x00, 0x00, 0x24, 0x00, 0x00 }; /* : */
    static const uint8_t g_pct[5]    = { 0x23, 0x13, 0x08, 0x64, 0x62 }; /* % */
    static const uint8_t g_minus[5]  = { 0x00, 0x08, 0x08, 0x08, 0x00 }; /* - */
    static const uint8_t g_slash[5]  = { 0x20, 0x10, 0x08, 0x04, 0x02 }; /* / */
    static const uint8_t g_ntilde[5] = { 0x7A, 0x09, 0x0A, 0x09, 0x72 }; /* n con tilde (minuscula) */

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

    /* Mayusculas */
    static const uint8_t g_A[5] = { 0x7E, 0x09, 0x09, 0x09, 0x7E };
    static const uint8_t g_B[5] = { 0x7F, 0x49, 0x49, 0x49, 0x36 };
    static const uint8_t g_C[5] = { 0x3E, 0x41, 0x41, 0x41, 0x22 };
    static const uint8_t g_D[5] = { 0x7F, 0x41, 0x41, 0x41, 0x3E };
    static const uint8_t g_F[5] = { 0x7F, 0x09, 0x09, 0x09, 0x01 };
    static const uint8_t g_G[5] = { 0x3E, 0x41, 0x41, 0x49, 0x3A };
    static const uint8_t g_H[5] = { 0x7F, 0x08, 0x08, 0x08, 0x7F };
    static const uint8_t g_J[5] = { 0x20, 0x40, 0x41, 0x3F, 0x01 };
    static const uint8_t g_K[5] = { 0x7F, 0x08, 0x14, 0x22, 0x41 };
    static const uint8_t g_M[5] = { 0x7F, 0x02, 0x04, 0x02, 0x7F };
    static const uint8_t g_O[5] = { 0x3E, 0x41, 0x41, 0x41, 0x3E };
    static const uint8_t g_P[5] = { 0x7F, 0x09, 0x09, 0x09, 0x06 };
    static const uint8_t g_R[5] = { 0x7F, 0x09, 0x09, 0x19, 0x66 };
    static const uint8_t g_T[5] = { 0x01, 0x01, 0x7F, 0x01, 0x01 };
    static const uint8_t g_X[5] = { 0x63, 0x14, 0x08, 0x14, 0x63 };
    static const uint8_t g_Y[5] = { 0x03, 0x04, 0x78, 0x04, 0x03 };

    /* Minusculas */
    static const uint8_t g_a[5] = { 0x20, 0x54, 0x54, 0x54, 0x78 };
    static const uint8_t g_c[5] = { 0x38, 0x44, 0x44, 0x44, 0x00 };
    static const uint8_t g_d[5] = { 0x38, 0x44, 0x44, 0x44, 0x7F };
    static const uint8_t g_e[5] = { 0x38, 0x54, 0x54, 0x54, 0x18 };
    static const uint8_t g_f[5] = { 0x08, 0x7E, 0x09, 0x01, 0x02 };
    static const uint8_t g_h[5] = { 0x7F, 0x04, 0x04, 0x04, 0x78 };
    static const uint8_t g_i[5] = { 0x00, 0x44, 0x7D, 0x40, 0x00 };
    static const uint8_t g_j[5] = { 0x20, 0x40, 0x44, 0x3D, 0x00 };
    static const uint8_t g_k[5] = { 0x7F, 0x10, 0x28, 0x44, 0x00 };
    static const uint8_t g_m[5] = { 0x7C, 0x04, 0x7C, 0x04, 0x7C };
    static const uint8_t g_n[5] = { 0x7C, 0x04, 0x04, 0x04, 0x78 };
    static const uint8_t g_o[5] = { 0x38, 0x44, 0x44, 0x44, 0x38 };
    static const uint8_t g_p[5] = { 0x7C, 0x14, 0x14, 0x14, 0x08 };
    static const uint8_t g_r[5] = { 0x7C, 0x08, 0x04, 0x04, 0x04 };
    static const uint8_t g_s[5] = { 0x48, 0x54, 0x54, 0x54, 0x24 };
    static const uint8_t g_t[5] = { 0x04, 0x3F, 0x44, 0x44, 0x00 };
    static const uint8_t g_y[5] = { 0x0C, 0x50, 0x50, 0x50, 0x3C };
    static const uint8_t g_z[5] = { 0x44, 0x64, 0x54, 0x4C, 0x44 };

    const uint8_t *src = vacio;             /* Por defecto: espacio en blanco */

    if ((c >= '0') && (c <= '9'))
    {
        src = g_dig[c - '0'];               /* Los digitos estan en orden en la tabla */
    }
    else
    {
        switch (c)                          /* Busca la letra en la lista */
        {
            case ':':  src = g_colon;  break;
            case '%':  src = g_pct;    break;
            case '-':  src = g_minus;  break;
            case '/':  src = g_slash;  break;
            case 0xF1: src = g_ntilde; break;
            case 'A':  src = g_A;      break;
            case 'B':  src = g_B;      break;
            case 'C':  src = g_C;      break;
            case 'D':  src = g_D;      break;
            case 'F':  src = g_F;      break;
            case 'G':  src = g_G;      break;
            case 'H':  src = g_H;      break;
            case 'J':  src = g_J;      break;
            case 'K':  src = g_K;      break;
            case 'M':  src = g_M;      break;
            case 'O':  src = g_O;      break;
            case 'P':  src = g_P;      break;
            case 'R':  src = g_R;      break;
            case 'T':  src = g_T;      break;
            case 'X':  src = g_X;      break;
            case 'Y':  src = g_Y;      break;
            case 'a':  src = g_a;      break;
            case 'c':  src = g_c;      break;
            case 'd':  src = g_d;      break;
            case 'e':  src = g_e;      break;
            case 'f':  src = g_f;      break;
            case 'h':  src = g_h;      break;
            case 'i':  src = g_i;      break;
            case 'j':  src = g_j;      break;
            case 'k':  src = g_k;      break;
            case 'm':  src = g_m;      break;
            case 'n':  src = g_n;      break;
            case 'o':  src = g_o;      break;
            case 'p':  src = g_p;      break;
            case 'r':  src = g_r;      break;
            case 's':  src = g_s;      break;
            case 't':  src = g_t;      break;
            case 'y':  src = g_y;      break;
            case 'z':  src = g_z;      break;
            default:   src = vacio;    break; /* Letra no disponible: espacio */
        }
    }

    memcpy(out, src, 5U);                   /* Entrega las 5 columnas */
}

/* Escribe un texto empezando en (x, y). Cada letra ocupa 6 pixeles de ancho. */
static void oled_texto(uint8_t x, uint8_t y, const char *txt)
{
    uint8_t cx = x;                         /* Columna donde va la letra actual */
    uint8_t glifo[5];                       /* Las 5 columnas de la letra actual */

    while (*txt != '\0')                    /* Recorre el texto hasta el final */
    {
        uint8_t ch = (uint8_t)(*txt);

        /* La 'n con tilde' en UTF-8 son 2 bytes (0xC3 0xB1): se convierte a 0xF1 */
        if ((ch == 0xC3U) && ((uint8_t)txt[1] == 0xB1U))
        {
            ch = 0xF1U;
            txt++;
        }

        obtener_glifo(ch, glifo);

        for (uint8_t col = 0U; col < 5U; col++)         /* 5 columnas */
        {
            uint8_t bits = glifo[col];
            for (uint8_t fila = 0U; fila < 7U; fila++)  /* 7 filas */
            {
                if ((bits & (uint8_t)(1U << fila)) != 0U)
                {
                    oled_pixel((uint8_t)(cx + col), (uint8_t)(y + fila), 1U);
                }
            }
        }

        cx = (uint8_t)(cx + FUENTE_ANCHO_PX);   /* Avanza a la siguiente letra */
        if (cx >= OLED_ANCHO)                   /* Se salio de la pantalla: corta */
        {
            break;
        }
        txt++;
    }
}

/* ============================================================================
 * 4. LAS 3 PANTALLAS
 * ============================================================================ */

/* Limita un valor al rango [min_v, max_v] */
static int32_t limitar_rango(int32_t val, int32_t min_v, int32_t max_v)
{
    if (val < min_v)
    {
        return min_v;
    }
    if (val > max_v)
    {
        return max_v;
    }
    return val;
}

/* Nombre que se muestra arriba a la derecha */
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

/* Barra superior: hora del RTC a la izquierda, nombre de la pantalla a la derecha */
static void dibujar_encabezado(const PantallaDatos_t *datos)
{
    char buf_hora[16];
    const char *nombre_modo = obtener_nombre_modo(datos->modo);
    uint8_t ancho_modo = (uint8_t)(strlen(nombre_modo) * FUENTE_ANCHO_PX); /* Ancho del nombre */
    uint8_t x_modo = (ancho_modo < OLED_ANCHO) ? (uint8_t)(OLED_ANCHO - ancho_modo) : 0U; /* Alineado a la derecha */

    snprintf(buf_hora, sizeof(buf_hora), "%02u:%02u:%02u",   /* Formato HH:MM:SS */
             (unsigned int)datos->hora,
             (unsigned int)datos->minuto,
             (unsigned int)datos->segundo);

    oled_texto(0U, ENCABEZADO_Y, buf_hora);
    oled_texto(x_modo, ENCABEZADO_Y, nombre_modo);
    oled_linea_h(0U, LINEA_DIVISORA_Y, OLED_ANCHO);           /* Linea separadora */
}

/* Pantalla 1: valores X/Y y fs a la izquierda, cuadro con bolita a la derecha */
static void dibujar_modo_joystick(const PantallaDatos_t *datos)
{
    char buf[20];
    int32_t x_min, x_max, y_min, y_max, rango, x_val, y_val;
    int16_t bola_x, bola_y;

    /* Textos con los valores del ADC (0 - 4095) */
    snprintf(buf, sizeof(buf), "X:%d", (int)datos->joy_x1);
    oled_texto(2U, 19U, buf);
    snprintf(buf, sizeof(buf), "Y:%d", (int)datos->joy_y1);
    oled_texto(2U, 33U, buf);

    /* Frecuencia de muestreo en Hz (la que se cambia con adcFrecuencia) */
    snprintf(buf, sizeof(buf), "fs:%lu", (unsigned long)datos->fs_hz);
    oled_texto(2U, 51U, buf);

    /* Cuadro donde se mueve la bolita */
    oled_rectangulo(JOY_CAJA_X, JOY_CAJA_Y, JOY_CAJA_TAM, JOY_CAJA_TAM);

    /* Limites por donde puede andar el centro de la bolita (sin tocar el borde) */
    x_min = (int32_t)JOY_CAJA_X + (int32_t)JOY_BOLA_RADIO + 2;
    x_max = (int32_t)JOY_CAJA_X + (int32_t)JOY_CAJA_TAM - (int32_t)JOY_BOLA_RADIO - 3;
    y_min = (int32_t)JOY_CAJA_Y + (int32_t)JOY_BOLA_RADIO + 2;
    y_max = (int32_t)JOY_CAJA_Y + (int32_t)JOY_CAJA_TAM - (int32_t)JOY_BOLA_RADIO - 3;

    rango = (int32_t)JOY_VAL_MAX - (int32_t)JOY_VAL_MIN;                 /* 4095 */
    x_val = limitar_rango(datos->joy_x1, JOY_VAL_MIN, JOY_VAL_MAX);
    y_val = limitar_rango(datos->joy_y1, JOY_VAL_MIN, JOY_VAL_MAX);

    /* Regla de tres: valor del ADC (0..4095) -> pixel dentro del cuadro */
#if JOY_INVERTIR_X
    bola_x = (int16_t)(x_max - ((x_val - JOY_VAL_MIN) * (x_max - x_min)) / rango); /* Derecha = valor bajo */
#else
    bola_x = (int16_t)(x_min + ((x_val - JOY_VAL_MIN) * (x_max - x_min)) / rango);
#endif
#if JOY_INVERTIR_Y
    bola_y = (int16_t)(y_max - ((y_val - JOY_VAL_MIN) * (y_max - y_min)) / rango); /* Arriba = valor alto */
#else
    bola_y = (int16_t)(y_min + ((y_val - JOY_VAL_MIN) * (y_max - y_min)) / rango);
#endif

    oled_circulo_lleno(bola_x, bola_y, (int16_t)JOY_BOLA_RADIO);
}

/* Pantalla 2: fecha del RTC */
static void dibujar_modo_fecha(const PantallaDatos_t *datos)
{
    char buf[24];

    if (datos->rtc_ok == 0U)                /* Si el RTC no responde, se avisa */
    {
        oled_texto(2U, 31U, "RTC no responde");
        return;
    }

    snprintf(buf, sizeof(buf), "%02u/%02u/%04u",        /* DD/MM/AAAA */
             (unsigned int)datos->dia, (unsigned int)datos->mes, (unsigned int)datos->anio);
    oled_texto(34U, 17U, buf);

    snprintf(buf, sizeof(buf), "Dia: %02u", (unsigned int)datos->dia);
    oled_texto(2U, 29U, buf);
    snprintf(buf, sizeof(buf), "Mes: %02u", (unsigned int)datos->mes);
    oled_texto(2U, 41U, buf);
    snprintf(buf, sizeof(buf), "A\xC3\xB1o: %04u", (unsigned int)datos->anio);
    oled_texto(2U, 53U, buf);
}

/* Una barra de brillo: texto "R:100%" y rectangulo lleno segun el porcentaje */
static void dibujar_barra_rgb(uint8_t y, char canal, uint8_t porcentaje)
{
    char buf[12];
    uint8_t pct = (uint8_t)limitar_rango(porcentaje, 0, 100);
    uint8_t ancho_interno = (uint8_t)(RGB_BARRA_ANCHO - 2U);                 /* Sin el borde */
    uint8_t ancho_lleno = (uint8_t)(((uint16_t)pct * ancho_interno) / 100U); /* Parte rellena */

    snprintf(buf, sizeof(buf), "%c:%3u%%", canal, (unsigned int)pct);
    oled_texto(0U, y, buf);

    oled_rectangulo(RGB_BARRA_X, y, RGB_BARRA_ANCHO, RGB_BARRA_ALTO);      /* Borde */
    if (ancho_lleno > 0U)
    {
        oled_rectangulo_lleno((uint8_t)(RGB_BARRA_X + 1U), (uint8_t)(y + 1U),
                              ancho_lleno, (uint8_t)(RGB_BARRA_ALTO - 2U));
    }
}

/* Pantalla 3: estado del LED RGB */
static void dibujar_modo_rgb(const PantallaDatos_t *datos)
{
    dibujar_barra_rgb(16U, 'R', datos->rgb_r);
    dibujar_barra_rgb(28U, 'G', datos->rgb_g);
    dibujar_barra_rgb(40U, 'B', datos->rgb_b);

    /* Modo actual del LED (cambia con los comandos rgbFijo / rgbRespirar) */
    oled_texto(0U, 54U, (datos->rgb_respirando != 0U) ? "Modo: respira DMA" : "Modo: fijo");
}

/* ============================================================================
 * 5. FUNCIONES PUBLICAS
 * ============================================================================ */

HAL_StatusTypeDef PantallaOLED_Init(I2C_HandleTypeDef *hi2c)
{
    /* Secuencia de arranque recomendada por la hoja de datos del SSD1306 */
    static const uint8_t init_cmds[] = {
        0xAEU,        /* Pantalla apagada mientras se configura */
        0xD5U, 0x80U, /* Divisor del reloj interno del oscilador */
        0xA8U, 0x3FU, /* Multiplex = 64 filas (pantalla de 64 de alto) */
        0xD3U, 0x00U, /* Sin desplazamiento vertical */
        0x40U,        /* La fila 0 de la RAM es la primera fila visible */
        0x8DU, 0x14U, /* Enciende la bomba de carga (genera el voltaje del panel) */
        0x20U, 0x02U, /* Modo de direccionamiento por paginas */
        0xA1U,        /* Espejo horizontal (columna 127 a la izquierda) */
        0xC8U,        /* Barrido vertical invertido (para que no salga de cabeza) */
        0xDAU, 0x12U, /* Configuracion de pines COM para 128x64 */
        0x81U, 0xCFU, /* Contraste */
        0xD9U, 0xF1U, /* Tiempo de pre-carga */
        0xDBU, 0x40U, /* Nivel de VCOMH */
        0xA4U,        /* Mostrar el contenido de la RAM */
        0xA6U,        /* Modo normal (no invertido) */
        0xAFU         /* Pantalla encendida */
    };

    if (hi2c == NULL)
    {
        return HAL_ERROR;
    }

    oled_i2c = hi2c;                        /* Guarda el bus para las siguientes funciones */
    HAL_Delay(100U);                        /* Espera a que la OLED termine de encender */

    for (uint32_t i = 0U; i < sizeof(init_cmds); i++)
    {
        HAL_StatusTypeDef st = oled_cmd(init_cmds[i]);
        if (st != HAL_OK)                   /* Si un comando falla, la OLED no esta conectada */
        {
            oled_i2c = NULL;                /* Evita seguir intentando escribir despues */
            return st;
        }
    }

    oled_limpiar();                         /* Imagen en negro */
    oled_actualizar();                      /* La envia a la pantalla */
    return HAL_OK;
}

void PantallaOLED_Dibujar(const PantallaDatos_t *datos)
{
    if (datos == NULL)
    {
        return;
    }

    oled_limpiar();                         /* 1. Borra la imagen anterior en RAM */
    dibujar_encabezado(datos);              /* 2. Barra superior con la hora */

    switch (datos->modo)                    /* 3. Contenido segun la pantalla activa */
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

    oled_actualizar();                      /* 4. Envia la imagen completa por I2C */
}
