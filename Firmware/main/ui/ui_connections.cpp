// Screen 1, Connexions (§ 4.1): IC4, Fenix, HRM 600.
#include "ui_main.h"
#include "ui_style.h"
#include "Ic4Client.h"
#include "ui_sound.h"

#include <stdio.h>

#define ROW_H 80

struct row_t { lv_obj_t *dot, *state, *extra; uint32_t color; };
static row_t s_ic4, s_fenix, s_hrm;
static lv_obj_t *s_retry;

static void retry_click(void *arg) { Sound_click(); Ic4_retryNow(); }

static row_t make_row(lv_obj_t *page, int index, const char *name)
{
    const int y = index * ROW_H;
    row_t r = {};
    r.dot = ui_rect(page, 14, y + 20, 18, 18, C_OFF, LV_RADIUS_CIRCLE);
    lv_obj_t *n = ui_label(page, &font_bold_24, C_TEXT, name);
    lv_obj_set_pos(n, 44, y + 12);
    r.state = ui_label(page, &font_txt_18, C_LABEL, "");
    lv_obj_set_pos(r.state, 44, y + 45);
    lv_obj_set_width(r.state, 300);
    lv_label_set_long_mode(r.state, LV_LABEL_LONG_MODE_CLIP);
    r.extra = ui_label(page, &font_txt_16, C_LABEL, "");
    lv_obj_align(r.extra, LV_ALIGN_TOP_RIGHT, -14, y + 22);
    ui_rect(page, 0, y + ROW_H - 1, UI_W, 1, C_LINE2, 0);
    return r;
}

static void set_row(row_t &r, uint32_t color, const char *state, const char *extra)
{
    if (r.color != color) { r.color = color; ui_set_bg(r.dot, color); }
    ui_set_text(r.state, state);
    ui_set_text(r.extra, extra);
}

void Connections_create(lv_obj_t *page)
{
    s_ic4 = make_row(page, 0, "IC4");
    s_fenix = make_row(page, 1, "Fenix");
    s_hrm = make_row(page, 2, "HRM 600");
    s_retry = lv_button_create(page);   // Rectangular secondary button (radius 6)
    lv_obj_remove_style_all(s_retry);
    lv_obj_set_size(s_retry, LV_SIZE_CONTENT, 44);
    lv_obj_set_style_pad_hor(s_retry, 16, 0);
    lv_obj_set_style_radius(s_retry, 6, 0);
    lv_obj_set_style_bg_opa(s_retry, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_retry, lv_color_hex(C_BTN2), 0);
    lv_obj_set_style_bg_color(s_retry, lv_color_hex(C_PM), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(s_retry, 1, 0);
    lv_obj_set_style_border_color(s_retry, lv_color_hex(C_OFF), 0);
    lv_obj_t *l = ui_label(s_retry, &font_txt_17, C_TEXT, "Réessayer");
    lv_obj_center(l);
    lv_obj_align(s_retry, LV_ALIGN_TOP_RIGHT, -14, 18);
    lv_obj_set_hidden(s_retry, true);
    lv_obj_add_event_cb(s_retry, [](lv_event_t *e) { retry_click(NULL); }, LV_EVENT_CLICKED, NULL);
}

static int seconds_left(int64_t at_us, int64_t now_us)
{
    const int64_t left = at_us - now_us;
    return left > 0 ? (int)((left + 999999) / 1000000) : 0;
}

void Connections_refresh(const ui_data_t *d)
{
    const bridge_status_t &b = d->b;
    char text[64];

    // IC4
    if (b.ic4_state == LINK_READY) {
        set_row(s_ic4, d->ic4_on ? C_OK : C_BUSY, d->ic4_on ? "Connecté" : "Connecté – aucune donnée", "FTMS");
    } else if (b.ic4_state == LINK_BACKOFF) {
        snprintf(text, sizeof(text), "Introuvable – nouvel essai dans %d s", seconds_left(b.ic4_retry_at_us, d->now_us));
        set_row(s_ic4, C_ERROR, text, "");
    } else {
        set_row(s_ic4, C_BUSY, "Recherche…", "");
    }
    ui_show(s_retry, b.ic4_state == LINK_BACKOFF);

    // Fenix (clients of the bridge)
    if (b.client_count > 0) set_row(s_fenix, C_OK, "Client connecté", "");
    else set_row(s_fenix, C_BUSY, "Diffusion – aucun client", "");

    // HRM 600
    const char *rr = d->rr_ok ? "RR ✓" : "";
    if (b.hrm_state == LINK_READY) {
        // Battery read once at each connection (-1 until known)
        if (b.hrm_battery >= 0) {
            snprintf(text, sizeof(text), "%s – batterie %d %%", d->hr_valid ? "Connecté" : "Connecté, aucune FC",
                     b.hrm_battery);
        } else {
            snprintf(text, sizeof(text), "%s", d->hr_valid ? "Connecté" : "Connecté – aucune FC");
        }
        set_row(s_hrm, d->hr_valid ? C_OK : C_BUSY, text, rr);
    } else if (b.hrm_state == LINK_BACKOFF) {
        if (b.hrm_secure_mode) snprintf(text, sizeof(text), "Mode sécurisé : 2 appuis sur son bouton");
        else snprintf(text, sizeof(text), "Introuvable – nouvel essai dans %d s", seconds_left(b.hrm_retry_at_us, d->now_us));
        set_row(s_hrm, C_ERROR, text, "");
    } else {
        set_row(s_hrm, C_BUSY, "Recherche…", "");
    }
}
