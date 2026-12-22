// Screen 4, VO₂ max (§ 4.4, 6.12): short hard intervals at a fixed time (4 × 4 min of Helgerud by default). Driven by the clock and
// the power; the heart rate reacts 1 to 3 min late, it is only shown and measured. Nothing is saved but the settings:
// the Fenix records the session (the user presses its Lap button), the summary stays until the next session.
#include "ui_main.h"
#include "ui_style.h"
#include "ui_store.h"
#include "ui_sound.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

static vo2_t s_vo2;

static lv_obj_t *s_banner, *s_banner_text;
static lv_obj_t *s_chrono, *s_chrono_sub, *s_power, *s_power_sub;
static lv_obj_t *s_cells_box, *s_cell[4];
static lv_obj_t *s_presets_box, *s_preset[VO2_PRESETS];
static lv_obj_t *s_summary, *s_btn_pause, *s_btn_skip, *s_btn_main, *s_btn_result, *s_gear;
static lv_obj_t *s_result, *s_res_table, *s_res_totals;
static ui_settings_t s_settings;

static bool running(void) { return s_vo2.state != VO2_IDLE && s_vo2.state != VO2_DONE; }

// ---- Summary (end of the session, kept until the next one) ----
static void result_fill(void)
{
    const vo2_settings_t &s = g_ui_store.vo2;
    lv_obj_clean(s_res_table);
    // 9 columns: a narrow N°, then 8 equal ones
    static const char *const HEAD[9] = {"N°", "W moy", "W fin", "% cible", "rpm", "FC moy", "FC max", "≥ 90 %", "+60 s"};
    const int first_w = 24, col_w = (UI_W - 28 - first_w) / 8;
    auto put = [&](const lv_font_t *font, uint32_t color, const char *text, int c, int y) {
        lv_obj_t *l = ui_label(s_res_table, font, color, text);
        lv_obj_set_width(l, c == 0 ? first_w : col_w);
        lv_obj_set_style_text_align(l, c == 0 ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_pos(l, c == 0 ? 0 : first_w + (c - 1) * col_w, y);
    };
    for (int c = 0; c < 9; c++) put(&font_txt_14, C_LABEL, HEAD[c], c, 0);
    for (int i = 0; i < s_vo2.effort_count && i < VO2_MAX_CYCLES; i++) {
        const vo2_effort_t &e = s_vo2.efforts[i];
        char cells[9][16];
        float p, hr, rpm;
        const bool has_p = vo2_effort_power(&e, &p), has_hr = vo2_effort_hr(&e, &hr), has_c = vo2_effort_cadence(&e, &rpm);
        snprintf(cells[0], sizeof(cells[0]), "%d", i + 1);
        if (has_p) snprintf(cells[1], sizeof(cells[1]), "%d", (int)lroundf(p)); else strcpy(cells[1], "--");
        if (e.p_last > 0) snprintf(cells[2], sizeof(cells[2]), "%d", (int)lroundf(e.p_last)); else strcpy(cells[2], "--");
        if (has_p && s.p_effort > 0) snprintf(cells[3], sizeof(cells[3]), "%d %%", (int)lroundf(100 * p / s.p_effort));
        else strcpy(cells[3], "--");
        if (has_c) snprintf(cells[4], sizeof(cells[4]), "%d", (int)lroundf(rpm)); else strcpy(cells[4], "--");
        if (has_hr) snprintf(cells[5], sizeof(cells[5]), "%d", (int)lroundf(hr)); else strcpy(cells[5], "--");
        if (e.hr_peak) snprintf(cells[6], sizeof(cells[6]), "%d", e.hr_peak); else strcpy(cells[6], "--");
        ui_mmss(cells[7], sizeof(cells[7]), e.t_hr90);
        if (e.hr_after) snprintf(cells[8], sizeof(cells[8]), "%d", e.hr_after); else strcpy(cells[8], "--");
        for (int c = 0; c < 9; c++) put(&font_txt_15, C_TEXT, cells[c], c, 22 + i * 20);
    }
    vo2_totals_t t;
    vo2_totals(&s_vo2, &t);
    char hr90[12], text[128], drop[32] = "";
    ui_mmss(hr90, sizeof(hr90), t.t_hr90);
    if (t.drop_valid) {
        snprintf(drop, sizeof(drop), " · 1er → dernier %+.1f %%", t.drop_pct);
        char *dot = strchr(drop, '.');
        if (dot) *dot = ',';
    }
    snprintf(text, sizeof(text), "≥ 90 %% FC max (%d) : %s · efforts %d W%s", (int)lroundf(0.9f * s.hr_max), hr90,
             (int)lroundf(t.p_mean), drop);
    ui_set_text(s_res_totals, text);
}

static void result_open(void *arg) { result_fill(); ui_overlay_open(s_result); }
static void result_close(void *arg) { ui_overlay_close(s_result); }

// ---- Settings ----
static void settings_fill(void)
{
    const vo2_settings_t &s = g_ui_store.vo2;
    char text[16];
    ui_mmss(text, sizeof(text), (float)s.warm_s);     ui_set_text(s_settings.value[0], text);
    ui_set_text(s_settings.value[1], s.surges ? "Oui" : "Non");
    ui_mmss(text, sizeof(text), (float)s.cool_s);     ui_set_text(s_settings.value[2], text);
    ui_mmss(text, sizeof(text), (float)s.effort_s);   ui_set_text(s_settings.value[3], text);
    ui_mmss(text, sizeof(text), (float)s.rest_s);     ui_set_text(s_settings.value[4], text);
    snprintf(text, sizeof(text), "%d", s.cycles);     ui_set_text(s_settings.value[5], text);
    snprintf(text, sizeof(text), "%d W", s.p_effort); ui_set_text(s_settings.value[6], text);
    snprintf(text, sizeof(text), "%d W", s.p_rest);   ui_set_text(s_settings.value[7], text);
    snprintf(text, sizeof(text), "%d", s.hr_max);     ui_set_text(s_settings.value[8], text);
}

static int step(int v, int dir, int lo, int hi, int inc)
{
    v += dir * inc;
    return v < lo ? lo : v > hi ? hi : v;
}

static void settings_step(int field, int dir)
{
    vo2_settings_t &s = g_ui_store.vo2;
    const vo2_settings_t before = s;
    switch (field) {
        case 0: s.warm_s = (int16_t)step(s.warm_s, dir, 60, 1800, 30); break;
        case 1: s.surges = dir > 0; break;
        case 2: s.cool_s = (int16_t)step(s.cool_s, dir, 0, 1200, 30); break;
        case 3: s.effort_s = (int16_t)step(s.effort_s, dir, 120, 360, 15); break;
        case 4: s.rest_s = (int16_t)step(s.rest_s, dir, 60, 300, 15); break;
        case 5: s.cycles = (uint8_t)step(s.cycles, dir, 2, VO2_MAX_CYCLES, 1); break;
        case 6: s.p_effort = (int16_t)step(s.p_effort, dir, 100, 600, 5); break;
        case 7: s.p_rest = (int16_t)step(s.p_rest, dir, 50, 300, 5); break;
        case 8: s.hr_max = (uint8_t)step(s.hr_max, dir, 150, 220, 1); break;
    }
    if (memcmp(&before, &s, sizeof(s)) != 0) UiStore_changed();
    settings_fill();
}

static void settings_open(void *arg) { settings_fill(); ui_overlay_open(s_settings.panel); }
static void settings_ok(void *arg) { ui_overlay_close(s_settings.panel); }

static void preset_click(void *arg)
{
    const vo2_preset_t &p = VO2_PRESET[(intptr_t)arg];
    vo2_settings_t &s = g_ui_store.vo2;
    if (s.cycles == p.cycles && s.effort_s == p.effort_s && s.rest_s == p.rest_s) return;
    s.cycles = p.cycles;
    s.effort_s = p.effort_s;
    s.rest_s = p.rest_s;
    UiStore_changed();
    Sound_click();
}

// ---- Buttons ----
static void main_click(void *arg)
{
    if (running()) {
        vo2_stop(&s_vo2);
        Sound_done();
        if (s_vo2.effort_count) result_open(NULL);
    } else {
        ui_overlay_close(s_result);
        vo2_start(&s_vo2);
        Sound_click();
    }
}

static void pause_click(void *arg)
{
    vo2_pause(&s_vo2, !s_vo2.paused);
    Sound_click();
}

static void play_event(vo2_event_t ev);

static void skip_click(void *arg) { play_event(vo2_skip(&s_vo2, &g_ui_store.vo2)); }

static void play_event(vo2_event_t ev)
{
    switch (ev) {
        case VO2_EV_COUNT:     Sound_count(); break;
        case VO2_EV_GO:        Sound_go(); break;
        case VO2_EV_SURGE:     Sound_go(); break;
        case VO2_EV_PHASE:
        case VO2_EV_SURGE_END: Sound_rest(); break;
        case VO2_EV_DONE:      Sound_done(); if (s_vo2.effort_count) result_open(NULL); break;
        default: break;
    }
}

void Vo2_tick(const ui_data_t *d)
{
    play_event(vo2_tick(&s_vo2, &g_ui_store.vo2, d->dt, d->power_valid, (float)d->power, d->hr_valid, d->hr,
                          d->cadence_valid, d->cadence));
}

// ---- Screen ----
static lv_obj_t *cell(lv_obj_t *parent, int x, const char *label)
{
    ui_label_c(parent, &font_txt_15, C_LABEL, x, 0, 120, label);
    return ui_label_c(parent, &font_num_30, C_TEXT, x, 26, 120, "--");
}

static lv_obj_t *button_box(lv_obj_t *page)
{
    lv_obj_t *box = lv_obj_create(page);
    lv_obj_remove_style_all(box);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_size(box, LV_SIZE_CONTENT, 36);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(box, 6, 0);
    lv_obj_align(box, LV_ALIGN_TOP_RIGHT, -14, 244);
    return box;
}

void Vo2_create(lv_obj_t *page)
{
    vo2_stop(&s_vo2);
    vo2_init(&s_vo2);

    s_banner = ui_rect(page, 14, 9, 452, 38, C_PM, 6);
    s_banner_text = ui_label(s_banner, &font_bold_22, C_TEXT, "");
    lv_obj_center(s_banner_text);

    // Phase clock (left) and power (right), 80 px digits: readable at 1 m
    s_chrono = ui_label_c(page, &font_num_80, C_TEXT, 0, y_num(56, 96, 80), 236, "");
    s_chrono_sub = ui_label_c(page, &font_txt_16, C_LABEL, 0, 148, 236, "");
    ui_rect(page, 236, 60, 1, 110, C_LINE, 0);
    s_power = ui_label_c(page, &font_num_80, C_TEXT, 244, y_num(56, 96, 80), 236, "--");
    s_power_sub = ui_label_c(page, &font_txt_16, C_LABEL, 244, 148, 236, "");

    // Smaller: mean power of the effort, heart rate, its peak in the effort, cadence (information only)
    ui_rect(page, 0, 176, UI_W, 1, C_LINE2, 0);
    s_cells_box = ui_container(page, 0, 182, UI_W, 58);
    s_cell[0] = cell(s_cells_box, 0, "Moy. effort");
    s_cell[1] = cell(s_cells_box, 120, "♥ FC");
    s_cell[2] = cell(s_cells_box, 240, "FC max effort");
    s_cell[3] = cell(s_cells_box, 360, "Cadence");

    // Ready: quick formats
    s_presets_box = ui_container(page, 0, 184, UI_W, 54);
    lv_obj_set_flex_flow(s_presets_box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s_presets_box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(s_presets_box, 8, 0);
    for (int i = 0; i < VO2_PRESETS; i++) {
        char text[16];
        snprintf(text, sizeof(text), "%d×%d", VO2_PRESET[i].cycles, VO2_PRESET[i].effort_s / 60);
        s_preset[i] = ui_ghost(s_presets_box, text, 44, &font_bold_18, preset_click, (void *)(intptr_t)i);
        lv_obj_set_width(s_preset[i], 80);
    }

    // Bottom row
    ui_rect(page, 0, 243, UI_W, 1, C_LINE, 0);
    s_summary = ui_label(page, &font_txt_15, C_LABEL, "");
    lv_obj_set_pos(s_summary, 14, y_txt(244, 35, &font_txt_15));
    lv_obj_t *box = button_box(page);
    s_btn_pause = ui_ghost(box, "Pause", 28, &font_bold_15, pause_click, NULL);
    s_btn_skip = ui_ghost(box, "Passer", 28, &font_bold_15, skip_click, NULL);
    s_btn_result = ui_ghost(box, "Résumé", 28, &font_bold_15, result_open, NULL);
    s_btn_main = ui_pill(box, "Démarrer", C_OK, 28, &font_bold_15, main_click, NULL);
    s_gear = ui_ghost(box, LV_SYMBOL_SETTINGS, 28, &lv_font_montserrat_16, settings_open, NULL);
    lv_obj_set_width(s_gear, 34);
    lv_obj_set_style_pad_hor(s_gear, 0, 0);

    static const char *const LABELS[9] = {"Échauffement", "Accélérations", "Retour au calme", "Effort", "Récupération",
                                          "Cycles", "Puissance effort", "Puissance récup.", "FC max (bpm)"};
    ui_settings_create(&s_settings, "Réglages VO₂ max", LABELS, 9,
                       "Accél. : 20 s à la puissance d'effort à 6:00 et 8:00. FC max : stats seulement.",
                       settings_step, settings_ok);
    lv_obj_set_style_text_font(s_settings.value[1], &font_bold_20, 0);   // "Oui" / "Non": letters

    // Summary panel
    s_result = ui_overlay_create();
    lv_obj_t *t = ui_label(s_result, &font_bold_20, C_TEXT, "Résumé VO₂ max");
    lv_obj_set_pos(t, 14, 14);
    lv_obj_t *ok = ui_pill(s_result, "OK", C_OK, 38, &font_bold_17, result_close, NULL);
    lv_obj_set_style_pad_hor(ok, 20, 0);
    lv_obj_align(ok, LV_ALIGN_TOP_RIGHT, -14, 7);
    s_res_table = ui_container(s_result, 14, 54, UI_W - 28, 22 + VO2_MAX_CYCLES * 20);
    s_res_totals = ui_label(s_result, &font_txt_15, C_TEXT, "");
    lv_obj_set_width(s_res_totals, UI_W - 28);
    lv_obj_set_pos(s_res_totals, 14, 54 + 22 + VO2_MAX_CYCLES * 20 + 6);
}

void Vo2_refresh(const ui_data_t *d)
{
    const vo2_settings_t &s = g_ui_store.vo2;
    char text[64], t1[12], t2[12];

    // Banner: phase, countdown before an effort, pause
    const int countdown = vo2_countdown(&s_vo2, &s);
    uint32_t bg = C_PM, fg = C_TEXT;
    switch (s_vo2.state) {
        case VO2_IDLE: snprintf(text, sizeof(text), "Prêt – choisis le format"); break;
        case VO2_WARM:
            if (vo2_surge(&s_vo2, &s)) { snprintf(text, sizeof(text), "Accélération – %d W", s.p_effort); bg = C_BUSY; fg = 0; }
            else { snprintf(text, sizeof(text), "Échauffement"); bg = C_Z1; fg = 0; }
            break;
        case VO2_EFFORT: snprintf(text, sizeof(text), "Effort %d/%d", s_vo2.cycle, s.cycles); bg = C_Z5; break;
        case VO2_REST: snprintf(text, sizeof(text), "Récupération %d/%d", s_vo2.cycle, s.cycles); bg = C_Z2; break;
        case VO2_COOL: snprintf(text, sizeof(text), "Retour au calme"); bg = C_Z1; fg = 0; break;
        case VO2_DONE: snprintf(text, sizeof(text), "Terminé – bravo"); bg = C_OK; fg = 0; break;
    }
    if (countdown > 0 && !s_vo2.paused) {
        snprintf(text, sizeof(text), "Effort %d/%d dans %d s", s_vo2.state == VO2_WARM ? 1 : s_vo2.cycle + 1, s.cycles,
                 countdown);
        bg = C_BUSY; fg = 0;
    }
    if (s_vo2.paused) { snprintf(text, sizeof(text), "Pause – touche Reprendre"); bg = C_DIM; fg = 0; }
    ui_set_bg(s_banner, bg);
    ui_set_color(s_banner_text, fg);
    ui_set_text(s_banner_text, text);

    // Phase clock: time left
    switch (s_vo2.state) {
        case VO2_IDLE: ui_mmss(text, sizeof(text), (float)s.warm_s); ui_set_text(s_chrono_sub, "échauffement"); break;
        case VO2_DONE: snprintf(text, sizeof(text), "%d×", s_vo2.effort_count); ui_set_text(s_chrono_sub, "efforts"); break;
        default: ui_mmss(text, sizeof(text), ceilf(vo2_left_s(&s_vo2, &s))); ui_set_text(s_chrono_sub, "reste"); break;
    }
    ui_set_text(s_chrono, text);
    ui_set_color(s_chrono, countdown > 0 && countdown <= 3 ? C_BUSY : C_TEXT);

    // Power (3 s) against the target: green ±5 %, orange above, blue below. The colour uses the 10 s average of the
    // phase: on the IC4 the power changes by 10 to 15 W from one pedal stroke to the next
    float p, pc;
    const float target = vo2_target_w(&s_vo2, &s);
    if (vo2_power(&s_vo2, &p)) {
        snprintf(text, sizeof(text), "%d", (int)lroundf(p));
        uint32_t color = C_TEXT;
        if (target > 0) {
            const band_pos_t pos = vo2_power_band(vo2_power_color(&s_vo2, &pc) ? pc : p, target);
            color = pos == BAND_IN ? C_OK : pos == BAND_ABOVE ? C_BUSY : C_Z2;
        }
        ui_set_color(s_power, color);
    } else {
        snprintf(text, sizeof(text), "--");
        ui_set_color(s_power, C_DIM);
    }
    ui_set_text(s_power, text);
    if (target > 0) snprintf(text, sizeof(text), "W · cible %d W", (int)lroundf(target));
    else snprintf(text, sizeof(text), "W · effort %d W", s.p_effort);
    ui_set_text(s_power_sub, text);

    // Cells: mean power of the effort (the current one, or the last one in the recovery), HR, HR peak, cadence
    const vo2_effort_t *e = s_vo2.effort_count ? &s_vo2.efforts[s_vo2.effort_count - 1] : NULL;
    float pm;
    if (e && vo2_effort_power(e, &pm)) snprintf(text, sizeof(text), "%d W", (int)lroundf(pm));
    else snprintf(text, sizeof(text), "--");
    ui_set_text(s_cell[0], text);
    if (d->hr_valid) snprintf(text, sizeof(text), "%d", d->hr); else snprintf(text, sizeof(text), "--");
    ui_set_text(s_cell[1], text);
    if (e && e->hr_peak) snprintf(text, sizeof(text), "%d", e->hr_peak); else snprintf(text, sizeof(text), "--");
    ui_set_text(s_cell[2], text);
    if (d->cadence_valid) snprintf(text, sizeof(text), "%d", (int)lroundf(d->cadence)); else snprintf(text, sizeof(text), "--");
    ui_set_text(s_cell[3], text);

    // Ready: formats instead of the cells; the one matching the settings is green
    const bool idle = s_vo2.state == VO2_IDLE;
    ui_show(s_presets_box, idle);
    ui_show(s_cells_box, !idle);
    for (int i = 0; i < VO2_PRESETS; i++) {
        const vo2_preset_t &pr = VO2_PRESET[i];
        const bool on = s.cycles == pr.cycles && s.effort_s == pr.effort_s && s.rest_s == pr.rest_s;
        ui_set_bg(s_preset[i], on ? C_OK : C_BTN2);
        lv_obj_t *l = lv_obj_get_child(s_preset[i], 0);
        if (l) ui_set_color(l, on ? 0x000000 : C_TEXT);
    }

    // Bottom row
    ui_mmss(t1, sizeof(t1), (float)s.effort_s);
    ui_mmss(t2, sizeof(t2), (float)s.rest_s);
    snprintf(text, sizeof(text), "%d × %s / %s · %d W", s.cycles, t1, t2, s.p_effort);
    ui_set_text(s_summary, text);
    const bool run = running();
    ui_show(s_btn_pause, run);
    ui_show(s_btn_skip, run);
    ui_show(s_btn_result, s_vo2.state == VO2_DONE && s_vo2.effort_count > 0);
    ui_show(s_gear, !run);
    if (run) ui_button_set(s_btn_pause, s_vo2.paused ? "Reprendre" : "Pause", C_BTN2);
    ui_button_set(s_btn_main, run ? "Arrêter" : s_vo2.state == VO2_DONE ? "Refaire" : "Démarrer", run ? C_BUSY : C_OK);
}

// ---- Console (tests, pictures) ----
void Vo2_action(int action)
{
    switch (action) {
        case 0: main_click(NULL); break;
        case 1: if (running()) pause_click(NULL); break;
        case 2: if (running()) skip_click(NULL); break;
        case 3: settings_open(NULL); break;
        case 4: if (s_vo2.effort_count) result_open(NULL); break;
        case 5: ui_overlay_close_all(); break;
        case 6: {   // Example: 4 efforts done, to see the summary
            static const float P[4] = {262, 258, 255, 247};
            static const uint8_t HR[4] = {160, 164, 166, 168}, PEAK[4] = {171, 174, 176, 178}, AFTER[4] = {132, 136, 139, 141};
            static const float T90[4] = {95, 130, 150, 170}, LAST[4] = {265, 255, 248, 236}, RPM[4] = {92, 91, 90, 88};
            vo2_start(&s_vo2);
            for (int i = 0; i < 4; i++) {
                vo2_effort_t &e = s_vo2.efforts[i];
                e.time_s = e.p_time = e.hr_time = 240;
                e.p_sum = P[i] * 240;
                e.hr_sum = HR[i] * 240.0f;
                e.hr_peak = PEAK[i];
                e.t_hr90 = T90[i];
                e.hr_after = AFTER[i];
                e.p_last = LAST[i];
                e.c_time = 240;
                e.c_sum = RPM[i] * 240;
            }
            s_vo2.effort_count = s_vo2.cycle = 4;
            vo2_stop(&s_vo2);
            result_open(NULL);
            break;
        }
    }
}
