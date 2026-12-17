#include "Buzzer.h"
#include "Config.h"

#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/ledc.h"
#include "esp_log.h"

#define BUZ_MODE      LEDC_LOW_SPEED_MODE
#define BUZ_TIMER     LEDC_TIMER_0
#define BUZ_CHANNEL   LEDC_CHANNEL_0
#define BUZ_RES       LEDC_TIMER_13_BIT     // 8192 steps: fine control of the low volumes
#define BUZ_DUTY_MAX  4096                  // 50 %: loudest
#define BUZ_GAP_MS    20

static const char *TAG = "Buzzer";

// Duty (13 bits) per note for a constant loudness, measured with a microphone (Firmware/test/buzzer).
// Index 0 = C6 (MIDI 84). C6..G6 and C#8 stay at 50 %: the buzzer cannot be louder there.
#define CAL_FIRST NOTE_C6
static const uint16_t cal_duty[] = {
    4096, 4096, 4096, 4096, 4096, 4096, 4096, 4096,     // C6  C#6 D6  D#6 E6  F6  F#6 G6
    1453, 1037,  581,  206,                             // G#6 A6  A#6 B6
     308,  467,  451,  310,  136,  210, 1044, 1497,     // C7  C#7 D7  D#7 E7  F7  F#7 G7
    1348, 1823, 1690, 1859,                             // G#7 A7  A#7 B7
    3351, 4096, 4096, 2730,                             // C8  C#8 D8  D#8
};
#define CAL_COUNT (sizeof(cal_duty) / sizeof(cal_duty[0]))

typedef struct {
    const buzzer_note_t *notes;     // Melody, or NULL for a single tone
    size_t count;
    uint16_t freq;                  // Single tone (Hz), 0 = stop
    uint16_t ms;
} request_t;

static QueueHandle_t queue;

float Buzzer_noteFreq(uint8_t note)
{
    return 440.0f * powf(2.0f, ((int)note - 69) / 12.0f);
}

// Calibrated duty for a frequency: interpolated on a semitone scale between the calibrated notes
static uint32_t duty_for(float freq)
{
    float n = 69.0f + 12.0f * log2f(freq / 440.0f) - CAL_FIRST;
    if (n <= 0) return cal_duty[0];
    if (n >= CAL_COUNT - 1) return cal_duty[CAL_COUNT - 1];
    int i = (int)n;
    float t = n - i;
    return (uint32_t)(cal_duty[i] + t * ((int)cal_duty[i + 1] - (int)cal_duty[i]));
}

static void output(float freq)
{
    if (freq <= 0) {
        ledc_set_duty(BUZ_MODE, BUZ_CHANNEL, 0);
    } else {
        ledc_set_freq(BUZ_MODE, BUZ_TIMER, (uint32_t)lroundf(freq));
        ledc_set_duty(BUZ_MODE, BUZ_CHANNEL, duty_for(freq));
    }
    ledc_update_duty(BUZ_MODE, BUZ_CHANNEL);
}

// Plays freq for ms then the gap; returns true if a new request arrived meanwhile (left in *next)
static bool play_step(float freq, uint16_t ms, request_t *next)
{
    output(freq);
    if (xQueueReceive(queue, next, pdMS_TO_TICKS(ms)) == pdTRUE) return true;
    output(0);
    return xQueueReceive(queue, next, pdMS_TO_TICKS(BUZ_GAP_MS)) == pdTRUE;
}

static void buzzer_task(void *arg)
{
    request_t r;
    bool pending = false;
    for (;;) {
        if (!pending) xQueueReceive(queue, &r, portMAX_DELAY);
        pending = false;
        if (r.notes) {
            for (size_t i = 0; i < r.count && !pending; i++) {
                const buzzer_note_t *n = &r.notes[i];
                pending = play_step(n->note == BUZZER_REST ? 0 : Buzzer_noteFreq(n->note), n->ms, &r);
            }
        } else if (r.freq) {
            pending = play_step(r.freq, r.ms, &r);
        }
        output(0);
    }
}

void Buzzer_init(void)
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
        .gpio_num = BUZZER_PIN,
        .speed_mode = BUZ_MODE,
        .channel = BUZ_CHANNEL,
        .timer_sel = BUZ_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&c));

    queue = xQueueCreate(1, sizeof(request_t));
    xTaskCreate(buzzer_task, "buzzer", 2048, NULL, 3, NULL);
    ESP_LOGI(TAG, "Ready on GPIO%d", BUZZER_PIN);
}

static void send(const request_t *r)
{
    if (queue) xQueueOverwrite(queue, r);    // The latest request wins
}

void Buzzer_play(const buzzer_note_t *notes, size_t count)
{
    request_t r = { notes, count, 0, 0 };
    send(&r);
}

void Buzzer_note(uint8_t note, uint16_t ms)
{
    if (note == BUZZER_REST) { Buzzer_stop(); return; }
    Buzzer_tone((uint16_t)lroundf(Buzzer_noteFreq(note)), ms);
}

void Buzzer_tone(uint16_t freq_hz, uint16_t ms)
{
    request_t r = { NULL, 0, freq_hz, ms };
    send(&r);
}

void Buzzer_stop(void)
{
    request_t r = { NULL, 0, 0, 0 };
    send(&r);
}
