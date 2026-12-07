/* ============================================================================
 * app.c - Aplicacion completa del examen de Taller V
 *
 * Que hace este codigo:
 *   Arranca cada modulo en el orden correcto y luego, en el bucle infinito, 
 *   atiende las tareas que no son urgentes:
 *     - Ejecutar los comandos que llegan por la UART.
 *     - Cambiar la pantalla de la OLED cuando se presiona el SW del joystick.
 *     - Leer la hora del RTC cada 500 ms.
 *     - Redibujar la OLED cada 200 ms.
 *
 *   Lo urgente (LED de estado, muestreo del ADC, recepcion/transmision UART,
 *   respiracion del RGB) lo hacen los timers, el DMA y las interrupciones,
 *   por eso en este archivo NO hay ningun HAL_Delay(): el bucle nunca se
 *   queda bloqueado esperando.
 *
 * Mapa de perifericos usados:
 *   TIM4  -> LED de estado (PH1), interrupcion cada 250 ms
 *   TIM3  -> PWM del LED RGB (PA6, PA7, PB1) + DMA1 Stream2 (respiracion)
 *   TIM2  -> Disparo TRGO (salida de disparo) del ADC1 (frecuencia de muestreo)
 *   ADC1  -> Joystick VRX (PA0) y VRY (PA1) + DMA2 Stream0
 *   USART2-> Comandos (PA2/PA3) + DMA1 Stream5 (RX) y Stream6 (TX)
 *   I2C1  -> OLED y RTC externo (PB8 = SCL, PB9 = SDA)
 *   EXTI  -> Boton SW del joystick (PB10)
 *   MCO1  -> PA8 (salida de reloj para el osciloscopio)
 * ============================================================================ */

#include "app.h"
#include "led_estado.h"
#include "reloj_mco1.h"
#include "reloj_rtc.h"
#include "bus_i2c1.h"
#include "pantalla_oled.h"
#include "led_rgb_pwm.h"
#include "joystick_adc.h"
#include "uart_comandos.h"

/* Tiempos de refresco de las tareas del bucle principal */
#define APP_PERIODO_RTC_MS   500U   /* Cada cuanto se lee la hora del RTC (500ms) */
#define APP_PERIODO_OLED_MS  200U   /* Cada cuanto se redibuja la OLED (200ms)*/

/* Variables globales para inspeccionar en el Watch del depurador */
uint8_t rtc_conectado = 0U;                 /* 1 = el RTC respondio por I2C */
rtc_fecha_hora_t hora_actual = {0};         /* Ultima hora leida del RTC */
HAL_StatusTypeDef oled_estado = HAL_ERROR;  /* HAL_OK = la OLED respondio */

/* Datos que se le entregan a la OLED para dibujar */
static PantallaDatos_t oled_datos = {
    .modo           = MODO_JOYSTICK,        /* Pantalla inicial: joystick */
    .joy_x1         = 2048,
    .joy_y1         = 2048
};

/* Cambia la pantalla de la OLED (la llaman el boton SW y el comando 'oled') */
void app_set_pantalla(uint8_t pantalla)
{
    if (pantalla <= (uint8_t)MODO_RGB)
    {
        oled_datos.modo = (ModoPantalla_t)pantalla;
    }
}

/* Copia los valores actuales de todos los modulos a la estructura de la OLED */
static void app_actualizar_datos_oled(void)
{
    led_rgb_estado_t rgb = led_rgb_get_estado();

    /* Barra superior y pantalla 2: datos del RTC */
    oled_datos.hora    = hora_actual.horas;
    oled_datos.minuto  = hora_actual.minutos;
    oled_datos.segundo = hora_actual.segundos;
    oled_datos.dia     = hora_actual.dia;
    oled_datos.mes     = hora_actual.mes;
    oled_datos.anio    = (uint16_t)(2000U + hora_actual.anio);
    oled_datos.rtc_ok  = rtc_conectado;

    /* Pantalla 1: sensor asignado (joystick por ADC).
     * X = eje horizontal, Y = eje vertical */
    oled_datos.joy_x1 = (int16_t)joystick_get_x();
    oled_datos.joy_y1 = (int16_t)joystick_get_y();
    oled_datos.fs_hz  = joystick_get_frecuencia();

    /* Pantalla 3: elemento de salida (LED RGB) */
    oled_datos.rgb_r = rgb.r;
    oled_datos.rgb_g = rgb.g;
    oled_datos.rgb_b = rgb.b;
    oled_datos.rgb_respirando = (rgb.modo == LED_RGB_MODO_RESPIRACION) ? 1U : 0U;
}

/* Se ejecuta una sola vez al encender o reiniciar la placa */
void app_init(void)
{
    reloj_mco1_init(); /* 1. CPU a 100 MHz, HSI + LSE + PLL, MCO1 en PA8 */
    led_estado_init(); /* 2. LED de estado con TIM4 (250 ms) */
    uart_comandos_init();/* 3. USART2 + DMA (consola de comandos) */
    led_rgb_init();/* 4. LED RGB con PWM (TIM3) + DMA */
    joystick_init();/* 5. ADC1 + TIM2 + DMA2 y boton SW */
    bus_i2c1_init(); /* 6. Bus I2C1 compartido (PB8/PB9) */
    rtc_conectado = rtc_reloj_init(); /* 7. RTC externo: 1 si responde en 0x68 */
    oled_estado = PantallaOLED_Init(&hi2c1); /* 8. Pantalla OLED en 0x3C */

    if (rtc_conectado == 0U)
    {
        uart_printf("AVISO: el RTC no responde (revise SDA/SCL y alimentacion)\r\n> ");
    }
    if (oled_estado != HAL_OK)
    {
        uart_printf("AVISO: la OLED no responde (revise SDA/SCL y direccion 0x3C)\r\n> ");
    }
}

/* Se repite sin parar mientras la placa este encendida */
void app_loop(void)
{
    static uint32_t ultimo_rtc  = 0U;/* Ultima vez que se leyo el RTC */
    static uint32_t ultimo_oled = 0U;/* Ultima vez que se dibujo la OLED */
    uint32_t ahora = HAL_GetTick();/* Milisegundos desde el arranque */

    /* 1. Comandos que llegaron por la UART */
    uart_comandos_loop();

    /* 2. Boton SW del joystick: pasa a la siguiente pantalla (0 -> 1 -> 2 -> 0) */
    if (joystick_sw_leer() != 0U)
    {
        app_set_pantalla((uint8_t)((oled_datos.modo + 1U) % 3U));
    }

    /* 3. Lectura del RTC cada 500 ms*/
    if ((ahora - ultimo_rtc) >= APP_PERIODO_RTC_MS)
    {
        ultimo_rtc = ahora;
        if (rtc_conectado != 0U)
        {
            (void)rtc_reloj_get(&hora_actual);
        }
    }

    /* 4. Redibujar la OLED cada 200 ms con los datos actualizados */
    if ((ahora - ultimo_oled) >= APP_PERIODO_OLED_MS)
    {
        ultimo_oled = ahora;
        if (oled_estado == HAL_OK)
        {
            app_actualizar_datos_oled();
            PantallaOLED_Dibujar(&oled_datos);
        }
    }
}
