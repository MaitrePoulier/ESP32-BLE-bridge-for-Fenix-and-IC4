// Test buzzer : Murata PKMCS1818E20A0-R1 (piézo passif, résonance ~4 kHz)
// entre IO32 et GND, piloté en PWM (LEDC).
//
// Au démarrage, attend 1,5 s une commande sur l'UART0 :
//   - aucune commande : joue la partition (main/partition.h, si présente) ou la fanfare, une seule fois (volume calibré)
//   - "T <freq_hz> <duty> <ms>" : joue un son (duty sur 13 bits, 0..8191), répond "OK"
//     (utilisé par le script de calibration au micro)
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/ledc.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "buzzer_cal.h"

#define BUZZER_GPIO   32
#define BUZ_MODE      LEDC_LOW_SPEED_MODE
#define BUZ_TIMER     LEDC_TIMER_0
#define BUZ_CHANNEL   LEDC_CHANNEL_0
#define BUZ_RES       LEDC_TIMER_13_BIT     // 8192 pas : réglage fin des faibles volumes
#define BUZ_DUTY_MAX  (1 << 13)

static const char *TAG = "buzzer";

// Notes en numéros MIDI (La4 = 69 = 440 Hz), gamme tempérée
enum { A3 = 57, D4 = 62, DS4, E4, F4, FS4, G4, GS4, A4, AS4, B4, C5, CS5, D5, DS5, E5, F5, FS5, G5, GS5, A5, AS5, B5, C6, CS6, D6 };
#define REST 0

// Transposition de 2 octaves : la tonalité (Ré majeur) est gardée, la mélodie tombe dans la zone du piézo
#define TRANSPOSE 24

typedef struct { uint8_t note; uint8_t units; } note_t;   // units : doubles croches (liaisons fusionnées)

// Fanfare originale (Ré majeur), jouée si main/partition.h est absent
static const note_t fanfare[] __attribute__((unused)) = {
    {A4,1},{A4,1},{A4,1},{D5,4},{A4,2},{D5,2},{FS5,2},{A5,6},{REST,1},
    {G5,2},{FS5,2},{E5,2},{FS5,2},{D5,4},{B4,2},{CS5,2},{D5,2},{E5,6},{REST,1},
    {A4,1},{A4,1},{A4,1},{D5,4},{FS5,2},{A5,2},{D6,4},{B5,2},{A5,2},{G5,2},{B5,2},{A5,6},{REST,1},
    {FS5,2},{G5,2},{E5,2},{FS5,2},{D5,2},{E5,2},{CS5,2},{E5,2},{D5,4},{REST,1},
    {D5,1},{FS5,1},{A5,1},{D6,8},
};

static void buzzer_raw(uint32_t freq, uint32_t duty)
{
    if (freq == 0 || duty == 0) {
        ledc_set_duty(BUZ_MODE, BUZ_CHANNEL, 0);
    } else {
        ledc_set_freq(BUZ_MODE, BUZ_TIMER, freq);
        ledc_set_duty(BUZ_MODE, BUZ_CHANNEL, duty > BUZ_DUTY_MAX / 2 ? BUZ_DUTY_MAX / 2 : duty);
    }
    ledc_update_duty(BUZ_MODE, BUZ_CHANNEL);
}

// Rapport cyclique calibré pour un volume constant (interpolation linéaire de la table)
static uint32_t buzzer_cal_duty(uint32_t freq)
{
    const int n = sizeof(buz_cal) / sizeof(buz_cal[0]);
    if (freq <= buz_cal[0].freq) return buz_cal[0].duty;
    if (freq >= buz_cal[n - 1].freq) return buz_cal[n - 1].duty;
    for (int i = 1; i < n; i++) {
        if (freq <= buz_cal[i].freq) {
            uint32_t f0 = buz_cal[i - 1].freq, f1 = buz_cal[i].freq;
            int32_t d0 = buz_cal[i - 1].duty, d1 = buz_cal[i].duty;
            return d0 + (d1 - d0) * (int32_t)(freq - f0) / (int32_t)(f1 - f0);
        }
    }
    return buz_cal[n - 1].duty;
}

static void buzzer_tone(uint32_t freq)
{
    buzzer_raw(freq, freq ? buzzer_cal_duty(freq) : 0);
}

static void play_part(const note_t *p, size_t n, uint32_t bpm)
{
    const uint32_t unit_ms = 60000 / bpm / 4;
    for (size_t i = 0; i < n; i++) {
        uint32_t f = p[i].note == REST ? 0
                   : (uint32_t)lroundf(440.0f * powf(2.0f, (p[i].note + TRANSPOSE - 69) / 12.0f));
        buzzer_tone(f);
        vTaskDelay(pdMS_TO_TICKS(p[i].units * unit_ms - 20));
        buzzer_tone(0);                 // courte coupure entre notes
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

#if __has_include("partition.h")
#include "partition.h"
#define HAS_PARTITION 1
#endif

// Lit une ligne sur l'UART0 ; renvoie la longueur, 0 si rien avant le délai
static int read_line(char *buf, int len, int timeout_ms)
{
    int n = 0;
    int64_t end = esp_timer_get_time() + (int64_t)timeout_ms * 1000;
    while (n < len - 1) {
        int64_t left = (end - esp_timer_get_time()) / 1000;
        if (timeout_ms >= 0 && left <= 0) break;
        uint8_t c;
        int r = uart_read_bytes(UART_NUM_0, &c, 1, timeout_ms < 0 ? portMAX_DELAY : pdMS_TO_TICKS(left));
        if (r <= 0) continue;
        if (c == '\r') continue;
        if (c == '\n') { if (n) break; else continue; }
        buf[n++] = (char)c;
    }
    buf[n] = 0;
    return n;
}

static void command_mode(char *line)
{
    ESP_LOGI(TAG, "Mode commande");
    do {
        unsigned f, d, ms;
        if (sscanf(line, "T %u %u %u", &f, &d, &ms) == 3) {
            buzzer_raw(f, d);
            vTaskDelay(pdMS_TO_TICKS(ms));
            buzzer_raw(0, 0);
            printf("OK\n");
        } else {
            printf("ERR\n");
        }
        fflush(stdout);
    } while (read_line(line, 64, -1) >= 0);
}

void app_main(void)
{
    ledc_timer_config_t t = {
        .speed_mode = BUZ_MODE,
        .duty_resolution = BUZ_RES,
        .timer_num = BUZ_TIMER,
        .freq_hz = 2000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&t));

    ledc_channel_config_t c = {
        .gpio_num = BUZZER_GPIO,
        .speed_mode = BUZ_MODE,
        .channel = BUZ_CHANNEL,
        .timer_sel = BUZ_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&c));

    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0));

    char line[64];
    if (read_line(line, sizeof(line), 1500) > 0) command_mode(line);

    ESP_LOGI(TAG, "Partition");
#ifdef HAS_PARTITION
    play_partition();
#else
    play_part(fanfare, sizeof(fanfare) / sizeof(fanfare[0]), 120);
#endif
    ESP_LOGI(TAG, "Fin");
}
