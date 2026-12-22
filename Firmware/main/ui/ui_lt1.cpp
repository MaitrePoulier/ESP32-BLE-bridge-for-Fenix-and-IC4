// Screen 5, Test LT1 (§ 4.5, 6.5, 6.8 to 6.10): warm-up ramp 120 → 150 W, then stages of + ΔP until "Arrêter" or
// α1 below the low bound for 30 s; LT1 at α1 = 0.75 and LT2 estimated at α1 = 0.5 by linear regression on the
// stages kept. The IC4 resistance is manual: the target is shown, the rider turns the knob.
#include "ui_main.h"
#include "ui_style.h"
#include "ui_store.h"
#include "ui_sound.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define BAR_X 30
#define BAR_Y 191
#define BAR_W 420

static lt1_t s_test;

// ---- Widgets ----
static lv_obj_t *s_stage, *s_btn, *s_gear, *s_time, *s_time_sub, *s_power, *s_target;
static lv_obj_t *s_alpha, *s_alpha_sub, *s_hr, *s_cad, *s_marker;
static lv_obj_t *s_running_box, *s_art, *s_status, *s_idle_box, *s_last, *s_result_btn;
static ui_settings_t s_settings;
// Result panel and confirmation
static lv_obj_t *s_result, *s_res_date, *s_res_lt1, *s_res_lt2, *s_res_table, *s_apply_btn;
static lv_obj_t *s_confirm, *s_confirm_text;

// ---- Formatting ----
static const char *const MONTHS[12] = {"janv.", "févr.", "mars", "avr.", "mai", "juin",
                                       "juil.", "août", "sept.", "oct.", "nov.", "déc."};

static void format_date(char *out, size_t size, int64_t date)
{
    if (date <= 0) { snprintf(out, size, "date inconnue"); return; }
    const time_t t = (time_t)date;
    struct tm local;
    localtime_r(&t, &local);
    snprintf(out, size, "%d %s %d", local.tm_mday, MONTHS[local.tm_mon], local.tm_year + 1900);
}

// α1 with a decimal comma: 2 decimals ("1,00"), or without a last 0 (short: "1,0", "0,5")
static void format_alpha(char *out, size_t size, float a, bool short_form)
{
    snprintf(out, size, "%.2f", a);
    char *dot = strchr(out, '.');
    if (dot) *dot = ',';
    const size_t n = strlen(out);
    if (short_form && n > 0 && out[n - 1] == '0') out[n - 1] = '\0';
}

// ---- Result panel (§ 4.5) ----
static void result_fill(void)
{
    const ui_store_t &st = g_ui_store;
    char text[96], a[12], b[12];
    const lt1_record_t *rec = st.history_count ? &st.history[0] : NULL;
    format_date(text, sizeof(text), rec ? rec->date : 0);
    ui_set_text(s_res_date, text);
    const bool valid = rec && rec->hr_lt1 > 0;
    if (valid) {
        snprintf(text, sizeof(text), "LT1 : %d bpm · %d W", rec->hr_lt1, rec->p_lt1);
        ui_set_color(s_res_lt1, C_OK);
    } else {
        format_alpha(a, sizeof(a), st.last.alpha_hi, true);
        format_alpha(b, sizeof(b), st.last.alpha_lo, true);
        snprintf(text, sizeof(text), "Pas assez de paliers entre %s et %s", a, b);
        ui_set_color(s_res_lt1, C_BUSY);
    }
    ui_set_text(s_res_lt1, text);
    if (valid) snprintf(text, sizeof(text), "LT2 (estimation, α1 = 0,5) : %d bpm · %d W", rec->hr_lt2, rec->p_lt2);
    else text[0] = '\0';
    ui_set_text(s_res_lt2, text);
    ui_show(s_apply_btn, valid);

    // Table: Palier | W | FC | α1 | Artef. %
    lv_obj_clean(s_res_table);
    const int col_w = (UI_W - 28) / 5;
    for (int i = 0; i < st.last.count; i++) {
        const lt1_stage_t &s = st.last.stages[i];
        const bool grey = s.status != STAGE_USED;
        const uint32_t color = grey ? C_DIM : C_TEXT;
        char cells[5][24];
        snprintf(cells[0], sizeof(cells[0]), "%d%s", s.number,
                 s.status == STAGE_EXCLUDED ? " exclu" : s.status == STAGE_OUT_OF_RANGE ? " hors plage" : "");
        snprintf(cells[1], sizeof(cells[1]), "%d", (int)lroundf(s.p));
        snprintf(cells[2], sizeof(cells[2]), "%d", (int)lroundf(s.hr));
        snprintf(cells[3], sizeof(cells[3]), "%.2f", s.alpha);
        snprintf(cells[4], sizeof(cells[4]), "%.1f", s.art);
        for (int c = 0; c < 5; c++) {
            const uint32_t col = c == 4 ? (s.status == STAGE_EXCLUDED ? C_ERROR : C_LABEL) : color;
            lv_obj_t *l = ui_label(s_res_table, &font_txt_15, col, cells[c]);
            lv_obj_set_width(l, col_w);
            lv_obj_set_style_text_align(l, c == 0 ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_RIGHT, 0);
            lv_obj_set_pos(l, c * col_w, i * 22 + 2);
        }
    }
}

static void result_open(void *arg) { result_fill(); ui_overlay_open(s_result); }
static void result_close(void *arg) { ui_overlay_close(s_confirm); ui_overlay_close(s_result); }

static int apply_target(void)
{
    const ui_store_t &st = g_ui_store;
    if (!st.history_count || st.history[0].hr_lt1 <= 0) return 0;
    return calc_apply_lt1(st.zones, st.history[0].hr_lt1);
}

static void confirm_open(void *arg)
{
    const int at = apply_target();
    if (!at) return;
    const int *Z = g_ui_store.zones;
    char text[160];
    snprintf(text, sizeof(text), "Haut de la zone 2 : %d → %d bpm (LT1 mesuré : %d bpm). La zone 3 commencera à %d bpm.",
             Z[2] - 1, at - 1, g_ui_store.history[0].hr_lt1, at);
    ui_set_text(s_confirm_text, text);
    ui_overlay_open(s_confirm);
}

static void confirm_cancel(void *arg) { ui_overlay_close(s_confirm); }

static void confirm_ok(void *arg)
{
    const int at = apply_target();
    ui_overlay_close(s_confirm);
    if (!at) return;
    int *Z = g_ui_store.zones;
    Z[2] = at;
    UiStore_changed();
    char text[64];
    snprintf(text, sizeof(text), "Zones mises à jour : zone 2 = %d–%d bpm", Z[1], at - 1);
    ui_toast(text);
}

static lv_obj_t *button_row(lv_obj_t *parent)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(box, 8, 0);
    return box;
}

static void result_create(void)
{
    s_result = ui_overlay_create();
    lv_obj_t *t = ui_label(s_result, &font_bold_20, C_TEXT, "Résultat du test LT1");
    lv_obj_set_pos(t, 14, 8);
    s_res_date = ui_label(s_result, &font_txt_14, C_LABEL, "");
    lv_obj_align(s_res_date, LV_ALIGN_TOP_RIGHT, -14, 13);
    s_res_lt1 = ui_label(s_result, &font_bold_22, C_OK, "");
    lv_obj_set_pos(s_res_lt1, 14, 38);
    s_res_lt2 = ui_label(s_result, &font_txt_15, C_LABEL, "");
    lv_obj_set_pos(s_res_lt2, 14, 70);

    static const char *const HEAD[5] = {"Palier", "W", "FC", "α1", "Artef. %"};
    const int col_w = (UI_W - 28) / 5;
    for (int c = 0; c < 5; c++) {
        lv_obj_t *h = ui_label(s_result, &font_txt_13, C_DIM, HEAD[c]);
        lv_obj_set_width(h, col_w);
        lv_obj_set_style_text_align(h, c == 0 ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_pos(h, 14 + c * col_w, 94);
    }
    ui_rect(s_result, 14, 113, UI_W - 28, 1, C_LINE, 0);

    // Table of the stages, scrolls vertically
    s_res_table = lv_obj_create(s_result);
    lv_obj_remove_style_all(s_res_table);
    lv_obj_set_size(s_res_table, UI_W - 28, 112);
    lv_obj_set_pos(s_res_table, 14, 115);
    lv_obj_set_scroll_dir(s_res_table, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_res_table, LV_SCROLLBAR_MODE_AUTO);

    lv_obj_t *box = button_row(s_result);
    lv_obj_align(box, LV_ALIGN_BOTTOM_RIGHT, -14, -8);
    s_apply_btn = ui_ghost(box, "Appliquer aux zones", 38, &font_txt_15, confirm_open, NULL);
    lv_obj_t *ok = ui_pill(box, "OK", C_OK, 38, &font_bold_15, result_close, NULL);
    lv_obj_set_style_pad_hor(ok, 20, 0);

    // Confirmation: small box over the result panel
    s_confirm = ui_overlay_create();
    lv_obj_set_style_bg_opa(s_confirm, LV_OPA_50, 0);
    lv_obj_t *c = lv_obj_create(s_confirm);
    lv_obj_remove_style_all(c);
    lv_obj_set_scrollable(c, false);
    lv_obj_set_size(c, 400, LV_SIZE_CONTENT);
    lv_obj_set_pos(c, 40, 49);
    lv_obj_set_style_pad_all(c, 18, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(C_BTN2), 0);
    lv_obj_set_style_border_width(c, 1, 0);
    lv_obj_set_style_border_color(c, lv_color_hex(C_OFF), 0);
    lv_obj_set_style_radius(c, 10, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(c, 8, 0);
    ui_label(c, &font_bold_18, C_TEXT, "Mettre à jour la zone 2 ?");
    s_confirm_text = ui_label(c, &font_txt_16, C_LABEL, "");
    lv_obj_set_width(s_confirm_text, lv_pct(100));
    lv_obj_set_style_text_line_space(s_confirm_text, 3, 0);
    box = button_row(c);
    lv_obj_set_width(box, lv_pct(100));
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_top(box, 6, 0);
    ui_ghost(box, "Annuler", 40, &font_txt_15, confirm_cancel, NULL);
    ui_pill(box, "Confirmer", C_OK, 40, &font_bold_15, confirm_ok, NULL);
}

// ---- Test ----
static int usable_stages(void)
{
    const lt1_settings_t &s = g_ui_store.lt1;
    int n = 0;
    for (int i = 0; i < s_test.stage_count; i++) {
        const lt1_stage_t &st = s_test.stages[i];
        if (st.reliable >= LT1_MIN_RELIABLE && st.alpha <= s.alpha_hi + 1e-4f && st.alpha >= s.alpha_lo - 1e-4f) n++;
    }
    return n;
}

static void finish(void)
{
    const lt1_settings_t &s = g_ui_store.lt1;
    lt1_stop(&s_test);
    Sound_done();
    if (s_test.stage_count == 0) {
        ui_toast("Test arrêté – aucun palier mesuré");
        return;
    }
    static lt1_last_t last;
    memset(&last, 0, sizeof(last));
    const time_t now = time(NULL);
    last.date = now > 1700000000 ? (int64_t)now : 0;
    last.count = (uint8_t)s_test.stage_count;
    memcpy(last.stages, s_test.stages, sizeof(lt1_stage_t) * s_test.stage_count);
    last.alpha_hi = s.alpha_hi;
    last.alpha_lo = s.alpha_lo;
    lt1_result_t r;
    lt1_compute(last.stages, last.count, s.alpha_hi, s.alpha_lo, &r);
    lt1_record_t rec = {};
    rec.date = last.date;
    if (r.valid) {
        rec.hr_lt1 = (int16_t)r.hr_lt1;
        rec.p_lt1 = (int16_t)r.p_lt1;
        rec.hr_lt2 = (int16_t)r.hr_lt2;
        rec.p_lt2 = (int16_t)r.p_lt2;
    }
    UiStore_addTest(&rec, &last);
    result_open(NULL);
}

// Power alerts (target ± 8 W): confirmed after 4 s (the power of the IC4 varies), repeated every 30 s out of the range
#define P_TOLERANCE_W     8.0f
#define P_ALERT_HOLD_S    4.0f
#define P_ALERT_REPEAT_S  30.0f
static band_alert_t s_alert;

void Lt1_tick(const ui_data_t *d)
{
    if (s_test.state != LT1_WARM && s_test.state != LT1_STAGE) return;
    const lt1_settings_t &s = g_ui_store.lt1;
    const lt1_state_t state_before = s_test.state;
    const int stage_before = s_test.stage;
    const float t_before = s_test.t;
    lt1_tick(&s_test, &s, d->dt);

    // New stage: new target, the power alerts start again; end of the stabilisation minute: the measure starts
    if (s_test.state != state_before || s_test.stage != stage_before) {
        Sound_stage();
        band_alert_reset(&s_alert, BAND_UNKNOWN);
    } else if (s_test.state == LT1_STAGE && t_before < LT1_SETTLE_S && s_test.t >= LT1_SETTLE_S) {
        Sound_measure();
    } else {
        const float target = lt1_target_w(&s_test, &s);
        const band_pos_t pos = d->power_valid ?
            band_pos((float)d->power, target - P_TOLERANCE_W, target + P_TOLERANCE_W) : BAND_UNKNOWN;
        switch (band_alert_update(&s_alert, pos, d->dt, P_ALERT_HOLD_S, P_ALERT_REPEAT_S)) {
            case ALERT_REACHED: Sound_reached(); break;
            case ALERT_ABOVE:   Sound_above(); break;
            case ALERT_BELOW:   Sound_below(); break;
            default: break;
        }
    }
    // α1 of the last 2 minutes, every 5 s: kept with the heart rate and the power of the moment
    if (d->alpha_new && d->hr_valid && d->power_valid) {
        if (lt1_sample(&s_test, &s, d->alpha, (float)d->hr, (float)d->power, d->art)) finish();
    }
}

static void toggle(void *arg)
{
    if (s_test.state == LT1_WARM || s_test.state == LT1_STAGE) {
        finish();
    } else {
        ui_overlay_close(s_result);
        lt1_start(&s_test);
        band_alert_reset(&s_alert, BAND_UNKNOWN);
    }
}

// ---- Settings (§ 4.5) ----
static void settings_fill(void)
{
    const lt1_settings_t &s = g_ui_store.lt1;
    char text[16];
    snprintf(text, sizeof(text), "%d W", s.first_w);   ui_set_text(s_settings.value[0], text);
    snprintf(text, sizeof(text), "+%d W", s.inc_w);    ui_set_text(s_settings.value[1], text);
    ui_mmss(text, sizeof(text), (float)s.dur_s);       ui_set_text(s_settings.value[2], text);
    format_alpha(text, sizeof(text), s.alpha_hi, false); ui_set_text(s_settings.value[3], text);
    format_alpha(text, sizeof(text), s.alpha_lo, false); ui_set_text(s_settings.value[4], text);
}

static int step_i(int v, int dir, int lo, int hi, int inc)
{
    v += dir * inc;
    return v < lo ? lo : v > hi ? hi : v;
}

// α1 bounds in hundredths: no rounding drift of the floats
static float step_a(float v, int dir, float lo, float hi)
{
    int c = (int)lroundf(v * 100) + dir * 5;
    const int clo = (int)lroundf(lo * 100), chi = (int)lroundf(hi * 100);
    c = c < clo ? clo : c > chi ? chi : c;
    return c / 100.0f;
}

static void settings_step(int field, int dir)
{
    lt1_settings_t &s = g_ui_store.lt1;
    const lt1_settings_t before = s;
    switch (field) {
        case 0: s.first_w = step_i(s.first_w, dir, 50, 400, 5); break;
        case 1: s.inc_w = step_i(s.inc_w, dir, 5, 50, 5); break;
        case 2: s.dur_s = step_i(s.dur_s, dir, 120, 600, 10); break;
        case 3: s.alpha_hi = step_a(s.alpha_hi, dir, s.alpha_lo + 0.10f, 1.50f); break;
        case 4: s.alpha_lo = step_a(s.alpha_lo, dir, 0.30f, s.alpha_hi - 0.10f); break;
    }
    if (memcmp(&before, &s, sizeof(s)) != 0) UiStore_changed();
    settings_fill();
}

static void settings_open(void *arg) { settings_fill(); ui_overlay_open(s_settings.panel); }
static void settings_ok(void *arg) { ui_overlay_close(s_settings.panel); }

// ---- Screen ----
static void marker_draw(lv_event_t *e)
{
    lv_obj_t *obj = (lv_obj_t *)lv_event_get_target(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    lv_draw_triangle_dsc_t dsc;
    lv_draw_triangle_dsc_init(&dsc);
    dsc.color = lv_color_hex(C_TEXT);
    dsc.opa = LV_OPA_COVER;
    dsc.p[0].x = a.x1;      dsc.p[0].y = a.y1;
    dsc.p[1].x = a.x2 + 1;  dsc.p[1].y = a.y1;
    dsc.p[2].x = (a.x1 + a.x2 + 1) / 2.0f; dsc.p[2].y = a.y2 + 1;
    lv_draw_triangle(lv_event_get_layer(e), &dsc);
}

static lv_obj_t *row_box(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *box = ui_container(parent, x, y, w, h);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(box, 8, 0);
    return box;
}

void Lt1_create(lv_obj_t *page)
{
    memset(&s_test, 0, sizeof(s_test));

    // Top row (y 41 to 111 on the screen): phase + buttons | time left | power and target
    s_stage = ui_label(page, &font_bold_20, C_TEXT, "");
    lv_obj_set_pos(s_stage, 14, 6);
    lv_obj_t *box = button_row(page);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(box, 6, 0);
    lv_obj_set_pos(box, 14, 34);
    s_btn = ui_pill(box, "Démarrer", C_OK, 30, &font_bold_15, toggle, NULL);
    s_gear = ui_ghost(box, LV_SYMBOL_SETTINGS, 30, &lv_font_montserrat_16, settings_open, NULL);
    lv_obj_set_width(s_gear, 34);
    lv_obj_set_style_pad_hor(s_gear, 0, 0);
    s_time = ui_label_c(page, &font_num_42, C_TEXT, 174, y_num(6, 42, 42), 152, "");
    s_time_sub = ui_label_c(page, &font_txt_13, C_LABEL, 164, y_txt(48, 15.6f, &font_txt_13), 172, "");
    s_power = ui_label(page, &font_num_30, C_TEXT, "");
    lv_obj_set_width(s_power, 140);
    lv_obj_set_style_text_align(s_power, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(s_power, 326, y_num(8, 36, 30));
    s_target = ui_label(page, &font_txt_15, C_LABEL, "");
    lv_obj_set_width(s_target, 150);
    lv_obj_set_style_text_align(s_target, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(s_target, 316, y_txt(44, 18, &font_txt_15));
    ui_rect(page, 0, 70, UI_W, 1, C_LINE, 0);

    // Middle: DFA α1 | heart rate | cadence, 3 columns of 160 (cadence asked by the user: steady pedalling in the test)
    ui_rect(page, 160, 75, 1, 92, C_LINE, 0);
    ui_rect(page, 320, 75, 1, 92, C_LINE, 0);
    ui_label_c(page, &font_txt_16, C_LABEL, 0, 75, 160, "DFA α1");
    s_alpha = ui_label_c(page, &font_num_56, C_DIM, 0, y_num(90, 58, 56), 160, "--");
    s_alpha_sub = ui_label_c(page, &font_txt_13, C_DIM, 0, 146, 160, "fenêtre 2 min\ntoutes les 5 s");
    ui_label_c(page, &font_txt_16, C_LABEL, 160, 75, 160, "♥ FC");
    s_hr = ui_label_c(page, &font_num_56, C_TEXT, 160, y_num(90, 58, 56), 160, "--");
    ui_label_c(page, &font_txt_13, C_DIM, 160, 146, 160, "bpm");
    ui_label_c(page, &font_txt_16, C_LABEL, 320, 75, 160, "Cadence");
    s_cad = ui_label_c(page, &font_num_56, C_TEXT, 320, y_num(90, 58, 56), 160, "--");
    ui_label_c(page, &font_txt_13, C_DIM, 320, 146, 160, "rpm");

    // α1 bar (§ 6.5): 1.2 on the left, 0.3 on the right
    ui_rect(page, BAR_X, BAR_Y, 210, 10, C_OK, 5);
    ui_rect(page, BAR_X + 213, BAR_Y, 111, 10, C_BUSY, 5);
    ui_rect(page, BAR_X + 327, BAR_Y, 93, 10, C_ERROR, 5);
    s_marker = lv_obj_create(page);
    lv_obj_remove_style_all(s_marker);
    lv_obj_set_clickable(s_marker, false);
    lv_obj_set_scrollable(s_marker, false);
    lv_obj_set_size(s_marker, 14, 11);
    lv_obj_add_event_cb(s_marker, marker_draw, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_set_hidden(s_marker, true);
    ui_label_c(page, &font_txt_13, C_LABEL, BAR_X + 160, BAR_Y + 13, 100, "0.75 · LT1");
    ui_label_c(page, &font_txt_13, C_LABEL, BAR_X + 277, BAR_Y + 13, 100, "0.5 · LT2");

    // Bottom (y 272 to 320 on the screen)
    ui_rect(page, 0, 231, UI_W, 1, C_LINE, 0);
    s_running_box = row_box(page, 14, 232, UI_W - 28, 47);
    s_art = ui_label(s_running_box, &font_txt_16, C_OK, "");
    s_status = ui_label(s_running_box, &font_bold_16, C_TEXT, "");
    s_idle_box = row_box(page, 14, 232, UI_W - 28, 47);
    s_last = ui_label(s_idle_box, &font_txt_15, C_LABEL, "");
    lv_obj_set_flex_grow(s_last, 1);
    lv_label_set_long_mode(s_last, LV_LABEL_LONG_MODE_DOTS);
    s_result_btn = ui_ghost(s_idle_box, "Résultat", 30, &font_txt_15, result_open, NULL);

    static const char *const LABELS[5] = {"Premier palier", "Incrément", "Durée des paliers",
                                          "α1 haut (régression)", "α1 bas (régression)"};
    ui_settings_create(&s_settings, "Réglages du test LT1", LABELS, 5,
                       "Rampe fixe 120 → 150 W en 10 min. Arrêt sur « Arrêter » ou α1 sous la borne basse pendant 30 s.",
                       settings_step, settings_ok);
    result_create();
}

void Lt1_refresh(const ui_data_t *d)
{
    const lt1_settings_t &s = g_ui_store.lt1;
    const bool running = s_test.state == LT1_WARM || s_test.state == LT1_STAGE;
    char text[96];

    // Phase, time left, target
    const float target = lt1_target_w(&s_test, &s);
    uint32_t target_color = C_LABEL, sub_color = C_LABEL;
    const char *sub = "";
    char target_text[32];
    switch (s_test.state) {
        case LT1_IDLE:
            ui_set_text(s_stage, "Prêt");
            ui_set_text(s_time, "10:00");
            sub = "rampe 120 → 150 W";
            snprintf(target_text, sizeof(target_text), "palier 1 : %d W", s.first_w);
            break;
        case LT1_WARM:
            ui_set_text(s_stage, "Échauffement");
            ui_mmss(text, sizeof(text), LT1_WARM_S - s_test.t);
            ui_set_text(s_time, text);
            sub = "rampe 120 → 150 W";
            break;
        case LT1_STAGE:
            snprintf(text, sizeof(text), "Palier %d", s_test.stage);
            ui_set_text(s_stage, text);
            ui_mmss(text, sizeof(text), s.dur_s - s_test.t);
            ui_set_text(s_time, text);
            if (s_test.t < LT1_SETTLE_S) { sub = "stabilisation (ignorée)"; sub_color = C_BUSY; }
            else { sub = "mesure en cours"; sub_color = C_OK; }
            break;
        case LT1_DONE:
            ui_set_text(s_stage, "Terminé");
            ui_set_text(s_time, "0:00");
            sub = "test fini";
            snprintf(target_text, sizeof(target_text), "%d paliers", s_test.stage_count);
            break;
    }
    if (running) {
        snprintf(target_text, sizeof(target_text), "cible %d W", (int)lroundf(target));
        target_color = d->power_valid && fabsf(d->power - target) < 8 ? C_OK : C_BUSY;
    }
    ui_set_text(s_time_sub, sub);
    ui_set_color(s_time_sub, sub_color);
    ui_set_text(s_target, target_text);
    ui_set_color(s_target, target_color);
    if (d->power_valid) snprintf(text, sizeof(text), "%d W", d->power);
    else snprintf(text, sizeof(text), "-- W");
    ui_set_text(s_power, text);
    ui_button_set(s_btn, running ? "Arrêter" : s_test.state == LT1_DONE ? "Refaire" : "Démarrer", running ? C_BUSY : C_OK);
    ui_show(s_gear, !running);

    // α1 and heart rate
    // Window with more than ALPHA_ART_MAX % of artifacts: the value is shown dimmed, not on the bar, not used
    const bool reliable = d->alpha_valid && d->art <= ALPHA_ART_MAX;
    if (d->alpha_valid) {
        snprintf(text, sizeof(text), "%.2f", d->alpha);
        ui_set_text(s_alpha, text);
        ui_set_color(s_alpha, !reliable ? C_DIM : d->alpha >= 0.75f ? C_OK : d->alpha >= 0.5f ? C_BUSY : C_ERROR);
        lv_obj_set_pos(s_marker, BAR_X + (int)lroundf(calc_alpha_bar_x(d->alpha, BAR_W)) - 7, BAR_Y - 14);
        ui_show(s_marker, reliable);
    } else {
        ui_set_text(s_alpha, "--");
        ui_set_color(s_alpha, C_DIM);
        ui_show(s_marker, false);
    }
    ui_set_text(s_alpha_sub, d->alpha_valid && !reliable ? "signal faible\nnon utilisé" : "fenêtre 2 min\ntoutes les 5 s");
    ui_set_color(s_alpha_sub, d->alpha_valid && !reliable ? C_ERROR : C_DIM);
    if (d->hr_valid) snprintf(text, sizeof(text), "%d", d->hr);
    else snprintf(text, sizeof(text), "--");
    ui_set_text(s_hr, text);
    if (d->cadence_valid) snprintf(text, sizeof(text), "%d", (int)lroundf(d->cadence));
    else snprintf(text, sizeof(text), "--");
    ui_set_text(s_cad, text);

    // Bottom
    ui_show(s_running_box, running);
    ui_show(s_idle_box, !running);
    if (running) {
        snprintf(text, sizeof(text), "Artefacts %.1f %%", d->alpha_valid ? d->art : 0.0f);
        char *dot = strchr(text, '.');
        if (dot) *dot = ',';
        ui_set_text(s_art, text);
        ui_set_color(s_art, d->alpha_valid && !reliable ? C_ERROR : C_OK);
        if (s_test.state == LT1_STAGE && s_test.t >= LT1_SETTLE_S && s_test.n_all >= LT1_MIN_RELIABLE &&
            s_test.n < LT1_MIN_RELIABLE) {
            ui_set_text(s_status, "Palier : α1 peu fiables");
            ui_set_color(s_status, C_ERROR);
        } else {
            snprintf(text, sizeof(text), "Paliers utilisables : %d", usable_stages());
            ui_set_text(s_status, text);
            ui_set_color(s_status, C_TEXT);
        }
    } else {
        const ui_store_t &st = g_ui_store;
        if (st.history_count) {
            const lt1_record_t &r = st.history[0];
            char date[24];
            format_date(date, sizeof(date), r.date);
            if (r.hr_lt1 > 0) snprintf(text, sizeof(text), "Dernier : %s · LT1 %d bpm · %d W", date, r.hr_lt1, r.p_lt1);
            else snprintf(text, sizeof(text), "Dernier : %s · pas de résultat", date);
        } else {
            snprintf(text, sizeof(text), "Aucun test enregistré");
        }
        ui_set_text(s_last, text);
        ui_show(s_result_btn, st.history_count > 0);
    }
}
