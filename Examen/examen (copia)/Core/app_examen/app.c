/* ============================================================================
 * app.c - Etapa 0: Base de la aplicacion (sin UART todavia)
 *
 * Que hace este codigo:
 * Es la plantilla inicial del programa. Sirve para comprobar que el proyecto
 * compila y arranca bien en la placa antes de empezar a agregar funciones
 * como la comunicacion serie (UART) o el control del PWM.
 * ============================================================================ */

/* Conecta este archivo con su cabecera para que main.c pueda llamar estas funciones */
#include "app.h"
#include "led_estado.h"
#include "reloj_mco1.h"
#include "reloj_rtc.h"
#include "pantalla_oled.h"
#include "led_rgb_pwm.h"
#include "pantalla_oled.h"

/* Variables globales para inspeccionar en el Watch del depurador */
uint8_t rtc_conectado = 0U;
rtc_fecha_hora_t hora_actual = {0};
volatile uint8_t oled_conectada = 0;
extern I2C_HandleTypeDef hi2c1;

PantallaDatos_t oled_datos = {
    .hora           = 17,
    .minuto         = 58,
    .segundo        = 0,
    .modo           = MODO_JOYSTICK,
    .joy_x1         = 2048,
    .joy_y1         = 2048,
    .dia            = 6,
    .mes            = 12,
    .anio           = 2026,
    .rgb_r          = 50,
    .rgb_g          = 80,
    .rgb_b          = 25,
    .led_periodo_ms = 500
};


/* Se ejecuta una sola vez al encender o reiniciar la placa.
   Aqui iran las configuraciones iniciales de nuestros modulos. */
void app_init(void)
{
   reloj_mco1_init();   /* 1. Sube a 100 MHz y enciende HSI, LSE y PLL */
   rtc_conectado = rtc_reloj_init(); /* Debe quedar en 1 si PB8/PB9 estan bien conectados */
   //rtc_reloj_set_hora(11,33, 0);
   led_estado_init();   /* 3. Inicia el LED de estado en PH1 */
   led_rgb_init();
   
   /* En tu inicializacion (despues de MX_I2C1_Init) */
   PantallaOLED_Init(&hi2c1);
   PantallaOLED_Dibujar(&oled_datos);
    
}

/* Se repite sin parar mientras la placa este encendida.
   Aqui iran las tareas principales que el programa debe revisar todo el tiempo. */
void app_loop(void)
{
   
   led_estado_loop();
   rtc_reloj_get(&hora_actual); /* Lee la hora real del chip externo por I2C */
  // led_rgb_set_color(255, 0, 0);   /* Rojo */
  // HAL_Delay(500);
  // led_rgb_set_color(0, 255, 0);   /* Verde */
  // HAL_Delay(500);
  // led_rgb_set_color(0, 0, 255);   /* Azul */
  // HAL_Delay(500);
   /* Dentro de void app_loop(void): */
for (uint8_t nivel = 0U; nivel <= 100U; nivel++) /* Recorre el nivel de la senal desde 0% hasta 100% */
{
    led_rgb_set_nivel(nivel);                    /* Actualiza el color del LED RGB segun el nivel actual */
    HAL_Delay(30U);                              /* Espera 30 ms entre cada paso (recorrido total de 3 segundos) */
}
  static uint32_t ultimo_refresco = 0U;

    if ((HAL_GetTick() - ultimo_refresco) >= 100U)
    {
        ultimo_refresco = HAL_GetTick();
        PantallaOLED_Dibujar(&oled_datos);
    }

}