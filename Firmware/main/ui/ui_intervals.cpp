// Screen 3, Intervalles (§ 4.3, 6.11): intervals at threshold on the bike. The time of a high intensity phase only
// counts while the heart rate is in the band [FC basse, FC haute].
#include "ui_main.h"
#include "ui_style.h"
#include "ui_store.h"
#include "ui_sound.h"

#include <stdio.h>
#include <string.h>

#define RING_CX 385
#define RING_CY 143
#define RING_R  64

static iv_t s_iv;

static lv_obj_t *s_banner, *s_banner_text;
static ui_gauge_t s_gauge;
static lv_obj_t *s_band, *s_hr, *s_ring, *s_ring_time, *s_ring_sub, *s_cycle, *s_total, *s_summary, *s_btn;
static ui_settings_t s_settings;

// Heart rate alerts in the high intensity phase: confirmed after 3 s, repeated every 30 s while out of the band
#define HR_ALERT_HOLD_S    3.0f
#define HR_ALERT_REPEAT_S  30.0f
static band_alert_t s_alert;

void Intervals_tick(const ui_data_t *d)
{
    const iv_settings_t &s = g_ui_store.iv;
    const iv_state_t before = s_iv.state;
    iv_tick(&s_iv, &s, d->dt, d->hr_valid, d->hr);

    // Sounds of the phases
    if (s_iv.state != before) {
        switch (s_iv.state) {
            case IV_UP:   Sound_go(); break;                       // After the warm-up or a rest: go
            case IV_ZONE: Sound_reached(); band_alert_reset(&s_alert, BAND_IN); break;
            case IV_REST: Sound_rest(); break;
            case IV_DONE: Sound_done(); break;
            default: break;
        }
        return;
    }
    if (s_iv.state != IV_ZONE) return;
    const band_pos_t pos = d->hr_valid ? band_pos((float)d->hr, (float)s.hr_lo, (float)s.hr_hi) : BAND_UNKNOWN;
    switch (band_alert_update(&s_alert, pos, d->dt, HR_ALERT_HOLD_S, HR_ALERT_REPEAT_S)) {
        case ALERT_REACHED: Sound_reached(); break;
        case ALERT_ABOVE:   Sound_above(); break;
        case ALERT_BELOW:   Sound_below(); break;
        default: break;
    }
}

// ---- Settings (§ 4.3) ----
static void settings_fill(void)
{
    const iv_settings_t &s = g_ui_store.iv;
    char text[16];
    ui_mmss(text, sizeof(text), (float)s.warm_s);  ui_set_text(s_settings.value[0], text);
    ui_mmss(text, sizeof(text), (float)s.high_s);  ui_set_text(s_settings.value[1], text);
    ui_mmss(text, sizeof(text), (float)s.rest_s);  ui_set_text(s_settings.value[2], text);
    snprintf(text, sizeof(text), "%d", s.cycles);  ui_set_text(s_settings.value[3], text);
    snprintf(text, sizeof(text), "%d bpm", s.hr_lo); ui_set_text(s_settings.value[4], text);
    snprintf(text, sizeof(text), "%d bpm", s.hr_hi); ui_set_text(s_settings.value[5], text);
}

static int step(int v, int dir, int lo, int hi, int inc)
{
    v += dir * inc;
    return v < lo ? lo : v > hi ? hi : v;
}

static void settings_step(int field, int dir)
{
    iv_settings_t &s = g_ui_store.iv;
    const iv_settings_t before = s;
    switch (field) {
        case 0: s.warm_s = step(s.warm_s, dir, 60, 1800, 10); break;
        case 1: s.high_s = step(s.high_s, dir, 30, 900, 10); break;
        case 2: s.rest_s = step(s.rest_s, dir, 30, 900, 10); break;
        case 3: s.cycles = step(s.cycles, dir, 1, 20, 1); break;
        case 4: s.hr_lo = step(s.hr_lo, dir, 100, s.hr_hi - 2, 1); break;
        case 5: s.hr_hi = step(s.hr_hi, dir, s.hr_lo + 2, 210, 1); break;
    }
    if (memcmp(&before, &s, sizeof(s)) != 0) UiStore_changed();
    settings_fill();
}

static void settings_open(void *arg) { settings_fill(); ui_overlay_open(s_settings.panel); }
static void settings_ok(void *arg) { ui_overlay_close(s_settings.panel); }

static void toggle(void *arg)
{
    if (s_iv.state == IV_IDLE || s_iv.state == IV_DONE) iv_start(&s_iv);
    else iv_stop(&s_iv);
}

// ---- Screen ----
void Intervals_create(lv_obj_t *page)
{
    iv_stop(&s_iv);

    s_banner = ui_rect(page, 14, 9, 452, 38, C_PM, 6);
    s_banner_text = ui_label(s_banner, &font_bold_22, C_TEXT, "");
    lv_obj_center(s_banner_text);

    // Heart rate gauge, centre (95, 190) on the screen, target band in white at radius 84
    ui_gauge_create(&s_gauge, page, 95, 149, HR_COLORS);
    s_band = ui_arc(page, 95, 149, 84, 4, C_TEXT, 0, 10);
    s_hr = ui_label_c(page, &font_num_52, C_TEXT, 15, y_num(137, 52, 52), 160, "--");
    ui_label_c(page, &font_txt_15, C_LABEL, 15, y_txt(189, 18, &font_txt_15), 160, "bpm");

    // Progress ring, centre (385, 184) on the screen, from 12 o'clock clockwise
    ui_arc(page, RING_CX, RING_CY, RING_R, 10, C_LINE2, 0, 360);
    s_ring = ui_arc(page, RING_CX, RING_CY, RING_R, 10, C_DIM, 270, 271);
    s_ring_time = ui_label_c(page, &font_num_40, C_TEXT, 325, y_num(117, 40, 40), 120, "");
    s_ring_sub = ui_label_c(page, &font_txt_14, C_LABEL, 315, y_txt(157, 17, &font_txt_14), 140, "");

    // Centre column
    ui_label_c(page, &font_txt_15, C_LABEL, 180, y_txt(89, 18, &font_txt_15), 120, "Cycle");
    s_cycle = ui_label_c(page, &font_num_38, C_TEXT, 180, y_num(107, 45.6f, 38), 120, "");
    ui_label_c(page, &font_txt_15, C_LABEL, 180, y_txt(167, 18, &font_txt_15), 120, "Total");
    s_total = ui_label_c(page, &font_num_24, C_TEXT, 180, y_num(185, 28.8f, 24), 120, "");

    // Bottom row, y 284 to 320 on the screen
    ui_rect(page, 0, 243, UI_W, 1, C_LINE, 0);
    s_summary = ui_label(page, &font_txt_15, C_LABEL, "");
    lv_obj_set_pos(s_summary, 14, y_txt(244, 35, &font_txt_15));
    lv_obj_t *box = lv_obj_create(page);   // Start / stop and settings, on the right
    lv_obj_remove_style_all(box);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_size(box, LV_SIZE_CONTENT, 36);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(box, 6, 0);
    lv_obj_align(box, LV_ALIGN_TOP_RIGHT, -14, 244);
    s_btn = ui_pill(box, "Démarrer", C_OK, 28, &font_bold_15, toggle, NULL);
    lv_obj_t *gear = ui_ghost(box, LV_SYMBOL_SETTINGS, 28, &lv_font_montserrat_16, settings_open, NULL);
    lv_obj_set_width(gear, 34);
    lv_obj_set_style_pad_hor(gear, 0, 0);

    static const char *const LABELS[6] = {"Échauffement facile", "Haute intensité", "Pause", "Cycles", "FC basse", "FC haute"};
    ui_settings_create(&s_settings, "Réglages des intervalles", LABELS, 6,
                       "Le temps compte seulement quand la FC est dans la plage.", settings_step, settings_ok);
}

void Intervals_refresh(const ui_data_t *d)
{
    const iv_settings_t &s = g_ui_store.iv;
    char text[64], t1[12], t2[12];
    const bool in_band = iv_in_band(&s, d->hr_valid, d->hr);

    // Banner, ring (§ 6.11)
    const char *banner = "";
    uint32_t bg = C_PM, fg = C_TEXT, ring = C_DIM;
    float frac = 0;
    char ring_time[16] = "", ring_sub[32] = "";
    switch (s_iv.state) {
        case IV_IDLE:
            banner = "Prêt – touche Démarrer";
            ui_mmss(ring_time, sizeof(ring_time), (float)s.warm_s);
            snprintf(ring_sub, sizeof(ring_sub), "facile");
            break;
        case IV_EASY:
            banner = "Facile"; bg = C_Z1; fg = 0x000000; ring = C_Z1;
            frac = s_iv.t / s.warm_s;
            ui_mmss(ring_time, sizeof(ring_time), s.warm_s - s_iv.t);
            snprintf(ring_sub, sizeof(ring_sub), "facile");
            break;
        case IV_UP:
        case IV_ZONE: {
            const bool good = s_iv.state == IV_ZONE && in_band;
            if (s_iv.state == IV_UP) {
                snprintf(text, sizeof(text), "Monte à %d–%d bpm", s.hr_lo, s.hr_hi);
            } else if (in_band) {
                snprintf(text, sizeof(text), "En zone – tiens");
            } else if (d->hr_valid && d->hr > s.hr_hi) {
                snprintf(text, sizeof(text), "Un peu trop haut");
            } else {
                snprintf(text, sizeof(text), "Remonte à %d bpm", s.hr_lo);
            }
            banner = text;
            bg = good ? C_OK : C_BUSY; fg = 0x000000; ring = bg;
            frac = s_iv.t_zone / s.high_s;
            ui_mmss(ring_time, sizeof(ring_time), s_iv.t_zone);
            ui_mmss(t1, sizeof(t1), (float)s.high_s);
            snprintf(ring_sub, sizeof(ring_sub), "/ %s en zone", t1);
            break;
        }
        case IV_REST:
            banner = "Ralentis – pause"; bg = C_Z2; ring = C_Z2;
            frac = s_iv.t / s.rest_s;
            ui_mmss(ring_time, sizeof(ring_time), s.rest_s - s_iv.t);
            snprintf(ring_sub, sizeof(ring_sub), "pause");
            break;
        case IV_DONE:
            banner = "Terminé – bravo"; ring = C_OK; frac = 1;
            snprintf(ring_time, sizeof(ring_time), "%d×", s.cycles);
            snprintf(ring_sub, sizeof(ring_sub), "cycles faits");
            break;
    }
    ui_set_bg(s_banner, bg);
    ui_set_color(s_banner_text, fg);
    ui_set_text(s_banner_text, banner);
    if (frac < 0.003f) frac = 0.003f;
    if (frac > 1) frac = 1;
    ui_arc_set(s_ring, 270, 270 + 360 * frac);
    lv_obj_set_style_arc_color(s_ring, lv_color_hex(ring), LV_PART_MAIN);
    ui_show(s_ring, s_iv.state != IV_IDLE);
    ui_set_text(s_ring_time, ring_time);
    ui_set_text(s_ring_sub, ring_sub);

    // Heart rate and target band
    if (d->hr_valid) snprintf(text, sizeof(text), "%d", d->hr);
    else snprintf(text, sizeof(text), "--");
    ui_set_text(s_hr, text);
    ui_gauge_set(&s_gauge, d->hr_bounds, (float)d->hr, d->hr_valid);
    ui_arc_set(s_band, calc_gauge_angle(d->hr_bounds, (float)s.hr_lo), calc_gauge_angle(d->hr_bounds, (float)s.hr_hi));

    snprintf(text, sizeof(text), "%d/%d", s_iv.cycle, s.cycles);
    ui_set_text(s_cycle, text);
    ui_mmss(text, sizeof(text), s_iv.total);
    ui_set_text(s_total, text);

    ui_mmss(t1, sizeof(t1), (float)s.high_s);
    ui_mmss(t2, sizeof(t2), (float)s.rest_s);
    snprintf(text, sizeof(text), "%d–%d bpm · %s / %s · %d×", s.hr_lo, s.hr_hi, t1, t2, s.cycles);
    ui_set_text(s_summary, text);

    const bool running = s_iv.state != IV_IDLE && s_iv.state != IV_DONE;
    ui_button_set(s_btn, running ? "Arrêter" : s_iv.state == IV_DONE ? "Refaire" : "Démarrer", running ? C_BUSY : C_OK);
}
