// Screen 2, Zone 2 (§ 4.2, 6.4): heart rate and cadence gauges, power, distance, session (duration, time in zone 2,
// W/bpm, calories) and its summary "Fin de séance" (cardiac drift).
#include "ui_main.h"
#include "ui_style.h"
#include "ui_store.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"

#define SAMPLE_PERIOD_S  5.0f
#define MAX_SAMPLES      4096         // 5 h 40 at one sample every 5 s

// ---- Session ----
static float s_duration, s_z2_time, s_dist_km, s_kcal, s_sample_timer;
static float s_last_bridge_km = -1;
static int s_last_energy = -1;
static uint16_t *s_p, *s_hr;          // Samples (P, HR) for the drift, in PSRAM
static int s_samples = 0;

// ---- Widgets ----
static ui_gauge_t s_hr_gauge, s_cad_gauge;
static lv_obj_t *s_hr_value, *s_hr_zone, *s_cad_value, *s_power, *s_distance;
static lv_obj_t *s_dur, *s_z2, *s_wpb, *s_cal;
static lv_obj_t *s_panel, *s_rows[6];

static void new_session(void)
{
    s_duration = s_z2_time = s_dist_km = s_kcal = s_sample_timer = 0;
    s_samples = 0;
}

void Zone2_tick(const ui_data_t *d)
{
    // Distance and energy of the IC4: only their increases count (the bridge distance returns to 0 after a pause)
    const float km = d->b.distance_km;
    if (s_last_bridge_km >= 0 && km > s_last_bridge_km) s_dist_km += km - s_last_bridge_km;
    s_last_bridge_km = km;
    const bool energy = d->ic4_on && d->b.ic4_data.energy_present;
    if (energy) {
        const int e = d->b.ic4_data.energy_total_kcal;
        if (s_last_energy >= 0 && e > s_last_energy) s_kcal += e - s_last_energy;
        s_last_energy = e;
    } else {
        s_last_energy = -1;
    }
    if (!d->ic4_on) return;

    s_duration += d->dt;
    if (!energy) s_kcal += d->power * d->dt / 1000.0f;          // Mechanical work (kJ) ≈ kcal burnt
    if (d->hr_valid && calc_hr_zone(g_ui_store.zones, d->hr) == 2) s_z2_time += d->dt;

    s_sample_timer += d->dt;
    if (s_sample_timer >= SAMPLE_PERIOD_S) {
        s_sample_timer -= SAMPLE_PERIOD_S;
        if (d->hr_valid && s_p && s_samples < MAX_SAMPLES) {
            s_p[s_samples] = (uint16_t)d->power;
            s_hr[s_samples] = (uint16_t)d->hr;
            s_samples++;
        }
    }
}

// ---- "Fin de séance" panel ----
static void panel_fill(void)
{
    char text[24];
    ui_mmss(text, sizeof(text), s_duration);
    ui_set_text(s_rows[0], text);
    ui_mmss(text, sizeof(text), s_z2_time);
    ui_set_text(s_rows[1], text);
    snprintf(text, sizeof(text), "%.2f km", s_dist_km);
    ui_set_text(s_rows[2], text);
    float wpb, drift;
    if (calc_mean_wpb(s_p, s_hr, s_samples, &wpb)) snprintf(text, sizeof(text), "%.2f", wpb);
    else snprintf(text, sizeof(text), "--");
    ui_set_text(s_rows[3], text);
    snprintf(text, sizeof(text), "%d", (int)lroundf(s_kcal));
    ui_set_text(s_rows[4], text);
    if (calc_drift(s_p, s_hr, s_samples, &drift)) {
        snprintf(text, sizeof(text), "%+.1f %%", drift);
        char *dot = strchr(text, '.');
        if (dot) *dot = ',';
        ui_set_color(s_rows[5], drift < 5 ? C_OK : C_BUSY);
    } else {
        snprintf(text, sizeof(text), "—");
        ui_set_color(s_rows[5], C_TEXT);
    }
    ui_set_text(s_rows[5], text);
}

static void open_panel(void *arg) { panel_fill(); ui_overlay_open(s_panel); }
static void close_panel(void *arg) { ui_overlay_close(s_panel); }
static void new_session_click(void *arg) { new_session(); ui_overlay_close(s_panel); }

static void panel_create(void)
{
    static const char *const LABELS[6] = {"Durée", "En zone 2", "Distance", "W/bpm moyen", "Calories", "Dérive cardiaque"};
    s_panel = ui_overlay_create();
    lv_obj_t *t = ui_label(s_panel, &font_bold_22, C_TEXT, "Fin de séance");
    lv_obj_set_pos(t, 24, 12);
    const int col_w = (UI_W - 48 - 24) / 2;
    for (int i = 0; i < 6; i++) {
        const int x = 24 + (i % 2) * (col_w + 24), y = 48 + (i / 2) * 46;
        lv_obj_t *l = ui_label(s_panel, &font_txt_15, C_LABEL, LABELS[i]);
        lv_obj_set_pos(l, x, y + 13);
        s_rows[i] = ui_label(s_panel, &font_num_24, i == 1 ? C_OK : C_TEXT, "");
        lv_obj_set_width(s_rows[i], col_w);
        lv_obj_set_style_text_align(s_rows[i], LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_pos(s_rows[i], x, y + 11);
        ui_rect(s_panel, x, y + 39, col_w, 1, C_LINE2, 0);
    }
    lv_obj_t *note = ui_label(s_panel, &font_txt_13, C_DIM,
                              "Dérive : écart de W/bpm entre la 1re et la 2e moitié de la séance. "
                              "Sous 5 % : bonne endurance.");
    lv_obj_set_width(note, UI_W - 48);
    lv_obj_set_pos(note, 24, 188);
    lv_obj_t *box = lv_obj_create(s_panel);
    lv_obj_remove_style_all(box);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_size(box, LV_SIZE_CONTENT, 40);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(box, 10, 0);
    lv_obj_align(box, LV_ALIGN_BOTTOM_RIGHT, -24, -10);
    lv_obj_t *b = ui_ghost(box, "Continuer", 40, &font_txt_15, close_panel, NULL);
    lv_obj_set_style_pad_hor(b, 18, 0);
    b = ui_pill(box, "Nouvelle séance", C_OK, 40, &font_bold_15, new_session_click, NULL);
    lv_obj_set_style_pad_hor(b, 18, 0);
}

// ---- Screen ----
static lv_obj_t *centre_value(lv_obj_t *page, int y_title, const char *title, const char *unit, lv_obj_t **value)
{
    ui_label_c(page, &font_txt_15, C_LABEL, 180, y_txt(y_title, 18, &font_txt_15), 120, title);
    *value = ui_label_c(page, &font_num_40, C_TEXT, 180, y_num(y_title + 18, 42, 40), 120, "--");
    return ui_label_c(page, &font_txt_14, C_LABEL, 180, y_txt(y_title + 60, 17, &font_txt_14), 120, unit);
}

static lv_obj_t *bottom_cell(lv_obj_t *page, int i, const char *title, uint32_t title_color, const lv_font_t *title_font,
                             uint32_t value_color)
{
    const int x = i * 120, y = 235;
    if (i > 0) ui_rect(page, x, y + 1, 1, UI_CONTENT_H - y - 1, C_LINE, 0);
    ui_label_c(page, title_font, title_color, x, y + 4, 120, title);
    return ui_label_c(page, &font_num_20, value_color, x, y_num(y + 20, 24, 20), 120, "");
}

void Zone2_create(lv_obj_t *page)
{
    s_p = (uint16_t *)heap_caps_malloc(MAX_SAMPLES * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    s_hr = (uint16_t *)heap_caps_malloc(MAX_SAMPLES * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    if (!s_p || !s_hr) s_p = s_hr = NULL;     // No drift without memory

    // Gauges: centres (95, 168) and (385, 168) on the screen
    ui_gauge_create(&s_hr_gauge, page, 95, 127, HR_COLORS);
    ui_label_c(page, &font_txt_18, C_TEXT, 15, 83, 160, "♥");
    s_hr_value = ui_label_c(page, &font_num_52, C_TEXT, 15, y_num(107, 52, 52), 160, "--");
    ui_label_c(page, &font_txt_15, C_LABEL, 15, y_txt(159, 18, &font_txt_15), 160, "bpm");
    s_hr_zone = ui_label_c(page, &font_txt_18, C_TEXT, 15, 195, 160, "");

    ui_gauge_create(&s_cad_gauge, page, 385, 127, CADENCE_COLORS);
    s_cad_value = ui_label_c(page, &font_num_52, C_TEXT, 305, y_num(107, 52, 52), 160, "--");
    ui_label_c(page, &font_txt_15, C_LABEL, 305, y_txt(159, 18, &font_txt_15), 160, "rpm");
    ui_label_c(page, &font_txt_18, C_TEXT, 305, 195, 160, "Cadence");

    // Centre column, x 180 to 300
    centre_value(page, 59, "Puissance", "W", &s_power);
    ui_rect(page, 200, 146, 80, 1, C_LINE, 0);
    centre_value(page, 157, "Distance", "km", &s_distance);

    // Bottom row, y 276 to 320 on the screen
    ui_rect(page, 0, 235, UI_W, 1, C_LINE, 0);
    s_dur = bottom_cell(page, 0, "Terminer", C_BUSY, &font_bold_13, C_TEXT);
    ui_click_area(page, 0, 236, 120, UI_CONTENT_H - 236, open_panel, NULL);
    s_z2 = bottom_cell(page, 1, "En zone 2", C_LABEL, &font_txt_13, C_OK);
    s_wpb = bottom_cell(page, 2, "W/bpm", C_LABEL, &font_txt_13, C_TEXT);
    s_cal = bottom_cell(page, 3, "Calories", C_LABEL, &font_txt_13, C_TEXT);

    panel_create();
    new_session();
}

void Zone2_refresh(const ui_data_t *d)
{
    char text[24];
    if (d->hr_valid) {
        snprintf(text, sizeof(text), "%d", d->hr);
        ui_set_text(s_hr_value, text);
        const int seg = ui_gauge_set(&s_hr_gauge, d->hr_bounds, (float)d->hr, true);
        snprintf(text, sizeof(text), "Zone %d", seg + 1);
        ui_set_text(s_hr_zone, text);
    } else {
        ui_set_text(s_hr_value, "--");
        ui_gauge_set(&s_hr_gauge, d->hr_bounds, 0, false);
        ui_set_text(s_hr_zone, "Zone –");
    }

    // IC4 not connected: power, cadence, W/bpm "--", cadence dot hidden
    if (d->cadence_valid) {
        snprintf(text, sizeof(text), "%d", (int)lroundf(d->cadence));
        ui_set_text(s_cad_value, text);
    } else {
        ui_set_text(s_cad_value, "--");
    }
    ui_gauge_set(&s_cad_gauge, CADENCE_BOUNDS, d->cadence, d->cadence_valid);
    if (d->power_valid) snprintf(text, sizeof(text), "%d", d->power);
    else snprintf(text, sizeof(text), "--");
    ui_set_text(s_power, text);
    snprintf(text, sizeof(text), s_dist_km < 100 ? "%.2f" : "%.1f", s_dist_km);
    ui_set_text(s_distance, text);

    ui_mmss(text, sizeof(text), s_duration);
    ui_set_text(s_dur, text);
    ui_mmss(text, sizeof(text), s_z2_time);
    ui_set_text(s_z2, text);
    if (d->power_valid && d->hr_valid) snprintf(text, sizeof(text), "%.2f", (float)d->power / d->hr);
    else snprintf(text, sizeof(text), "--");
    ui_set_text(s_wpb, text);
    snprintf(text, sizeof(text), "%d", (int)lroundf(s_kcal));
    ui_set_text(s_cal, text);

    if (!lv_obj_is_hidden(s_panel)) panel_fill();
}
