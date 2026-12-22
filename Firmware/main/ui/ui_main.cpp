// User interface of the IC4 Bridge: top bar with the ‹ › page buttons, data of the bridge, RR intervals and DFA α1
// (see ui_main.h). Everything runs in the LVGL loop.
#include "ui_main.h"
#include "ui_style.h"
#include "ui_store.h"
#include "ui_calc.h"
#include "ui_sound.h"
#include "Config.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "esp_timer.h"

#define TICK_MS          100
#define PAGES            6
#define ALPHA_PERIOD_S   5.0f
#define RR_STALE_US      (5 * 1000000LL)    // No RR that long: α1 not valid, the correction starts again

static const char *const PAGE_NAMES[PAGES] = {"Connexions", "Zone 2", "Seuil", "VO₂ max", "Test LT1", "Zones de FC"};

static lv_obj_t *s_pages[PAGES];
static int s_page = 0;
static lv_obj_t *s_title, *s_page_dots[PAGES], *s_dots_box, *s_pills_box, *s_pills[3], *s_clock;

static ui_data_t s_data;
static int64_t s_last_tick_us = 0;

// RR intervals and DFA α1
static rr_proc_t s_rr;
static uint32_t s_rr_seen = 0;
static float s_alpha_timer = 0;
static float s_window[RR_RING], s_scratch[RR_RING];
static bool s_alpha_valid = false;
static float s_alpha = 0, s_art = 0;

// Page buttons of the top bar (the swipe did not work well on the resistive screen)
#define NAV_X      118          // ‹ (after the longest screen name), then the page dots, then ›
#define NAV_W      48
#define NAV_H      34

static void show_page(int page);

// =============================================================================================================
// Top bar (§ 3.1)
// =============================================================================================================

static lv_obj_t *dot(lv_obj_t *parent, int size, uint32_t color)
{
    lv_obj_t *d = lv_obj_create(parent);
    lv_obj_remove_style_all(d);
    lv_obj_set_clickable(d, false);
    lv_obj_set_scrollable(d, false);
    lv_obj_set_size(d, size, size);
    lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(d, lv_color_hex(color), 0);
    return d;
}

static lv_obj_t *flex_row(lv_obj_t *parent, int gap)
{
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_remove_style_all(c);
    lv_obj_set_clickable(c, false);
    lv_obj_set_scrollable(c, false);
    lv_obj_set_size(c, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(c, gap, 0);
    return c;
}

static void top_bar_create(lv_obj_t *scr)
{
    s_title = ui_label(scr, &font_txt_18, C_LABEL, "");
    lv_obj_set_pos(s_title, 12, y_txt(0, 40, &font_txt_18));

    // ‹ dots › at fixed places: the buttons do not move from one screen to the next
    lv_obj_t *prev = ui_ghost(scr, LV_SYMBOL_LEFT, NAV_H, &lv_font_montserrat_20,
                              [](void *) { show_page((s_page + PAGES - 1) % PAGES); }, NULL);
    lv_obj_set_width(prev, NAV_W);
    lv_obj_set_style_pad_hor(prev, 0, 0);
    lv_obj_set_pos(prev, NAV_X, (40 - NAV_H) / 2);
    s_dots_box = flex_row(scr, 5);
    for (int i = 0; i < PAGES; i++) s_page_dots[i] = dot(s_dots_box, 6, C_OFF);
    lv_obj_set_pos(s_dots_box, NAV_X + NAV_W + 10, 17);
    lv_obj_t *next = ui_ghost(scr, LV_SYMBOL_RIGHT, NAV_H, &lv_font_montserrat_20,
                              [](void *) { show_page((s_page + 1) % PAGES); }, NULL);
    lv_obj_set_width(next, NAV_W);
    lv_obj_set_style_pad_hor(next, 0, 0);
    lv_obj_set_pos(next, NAV_X + NAV_W + 10 + PAGES * 6 + (PAGES - 1) * 5 + 10, (40 - NAV_H) / 2);

    lv_obj_t *right = flex_row(scr, 24);
    lv_obj_set_height(right, 40);
    lv_obj_align(right, LV_ALIGN_TOP_RIGHT, -12, 0);
    s_pills_box = flex_row(right, 8);
    for (int i = 0; i < 3; i++) s_pills[i] = dot(s_pills_box, 10, C_OFF);

    // Clock centred in the free space between › and the link dots (dots: 3 × 10 + 2 × 8, 12 from the right edge)
    const int32_t next_end = NAV_X + NAV_W + 10 + PAGES * 6 + (PAGES - 1) * 5 + 10 + NAV_W;
    const int32_t pills_x = UI_W - 12 - (3 * 10 + 2 * 8);
    s_clock = ui_label_c(scr, &font_num_24, C_DIM, next_end, y_txt(0, 40, &font_num_24), pills_x - next_end, "--:--");

    ui_rect(scr, 0, 40, UI_W, 1, C_LINE, 0);
}

static void top_bar_page(void)
{
    ui_set_text(s_title, PAGE_NAMES[s_page]);
    for (int i = 0; i < PAGES; i++) ui_set_bg(s_page_dots[i], i == s_page ? C_TEXT : C_OFF);
    ui_show(s_pills_box, s_page != 0);     // The Connexions screen shows the full state
}

static uint32_t link_color(link_state_t state, bool ok)
{
    if (state == LINK_READY) return ok ? C_OK : C_BUSY;
    if (state == LINK_BACKOFF) return C_ERROR;
    return C_BUSY;
}

static void top_bar_refresh(const ui_data_t *d)
{
    char text[16] = "--:--";
    const time_t t = time(NULL);
    const bool known = t > 1700000000;     // Set by SNTP at boot (WiFi); dimmed --:-- as long as the time is not known
    if (known) {
        struct tm local;
        localtime_r(&t, &local);
        snprintf(text, sizeof(text), "%d:%02d", local.tm_hour, local.tm_min);
    }
    ui_set_text(s_clock, text);
    ui_set_color(s_clock, known ? C_TEXT : C_DIM);

    ui_set_bg(s_pills[0], link_color(d->b.ic4_state, d->ic4_on));
    ui_set_bg(s_pills[1], d->b.client_count > 0 ? C_OK : C_BUSY);
    ui_set_bg(s_pills[2], link_color(d->b.hrm_state, d->hr_valid));
}

// =============================================================================================================
// Data of a tick
// =============================================================================================================

static void rr_update(ui_data_t *d)
{
    const bridge_status_t &b = d->b;
    const bool fresh = b.rr_last_us != 0 && d->now_us - b.rr_last_us <= RR_STALE_US;
    if (!fresh) {
        // No RR any more (strap lost or taken off): the series starts again with the next intervals
        if (s_rr.count) rr_reset(&s_rr);
        s_rr_seen = b.rr_total;
        s_alpha_valid = false;
    } else if (b.rr_total - s_rr_seen > BRIDGE_RR_RING) {
        // Intervals lost (the LVGL loop was held up): the series restarts with those still in the ring
        rr_reset(&s_rr);
        s_rr_seen = b.rr_total - BRIDGE_RR_RING;
        s_alpha_valid = false;
    }
    while (s_rr_seen != b.rr_total) {
        const bridge_rr_t &e = b.rr_ring[s_rr_seen % BRIDGE_RR_RING];
        rr_input(&s_rr, e.t_ms, e.rr_ms, e.hr);
        s_rr_seen++;
    }
    d->rr_ok = fresh;

    d->alpha_new = false;
    s_alpha_timer += d->dt;
    if (s_alpha_timer >= ALPHA_PERIOD_S) {
        s_alpha_timer -= ALPHA_PERIOD_S;
        if (s_alpha_timer > ALPHA_PERIOD_S) s_alpha_timer = 0;
        float art = 0, alpha;
        const int n = rr_window(&s_rr, s_window, &art);
        if (fresh && calc_dfa_alpha1(s_window, n, s_scratch, &alpha)) {
            s_alpha = alpha;
            s_art = art;
            s_alpha_valid = true;
            d->alpha_new = true;
        } else {
            s_alpha_valid = false;
        }
    }
    d->alpha_valid = s_alpha_valid;
    d->alpha = s_alpha;
    d->art = s_art;
}

static void data_update(ui_data_t *d)
{
    Bridge_getStatus(&d->b);
    d->now_us = esp_timer_get_time();
    d->dt = s_last_tick_us ? (float)((d->now_us - s_last_tick_us) / 1e6) : 0;
    if (d->dt > 1.0f) d->dt = 1.0f;      // The loop was held up: no jump of the clocks
    s_last_tick_us = d->now_us;

    const bridge_status_t &b = d->b;
    d->ic4_on = b.ic4_state == LINK_READY && b.ic4_last_frame_us != 0 &&
                d->now_us - b.ic4_last_frame_us <= (int64_t)FTMS_TIMEOUT_MS * 1000;
    d->power_valid = d->ic4_on && b.ic4_data.power_present;
    d->power = d->power_valid ? (b.ic4_data.power_w > 0 ? b.ic4_data.power_w : 0) : 0;
    d->cadence_valid = d->ic4_on && b.ic4_data.cadence_present;
    d->cadence = d->cadence_valid ? b.ic4_data.cadence_rpm : 0;
    d->hr_valid = b.hr_last_us != 0 && b.hr_bpm > 0 && d->now_us - b.hr_last_us <= (int64_t)HR_TIMEOUT_MS * 1000;
    d->hr = d->hr_valid ? b.hr_bpm : 0;
    calc_hr_bounds(g_ui_store.zones, d->hr_bounds);
    rr_update(d);
}

// =============================================================================================================
// Screens
// =============================================================================================================

static void page_refresh(const ui_data_t *d)
{
    switch (s_page) {
        case 0: Connections_refresh(d); break;
        case 1: Zone2_refresh(d); break;
        case 2: Intervals_refresh(d); break;
        case 3: Vo2_refresh(d); break;
        case 4: Lt1_refresh(d); break;
        case 5: Zones_refresh(d); break;
    }
}

static void show_page(int page)
{
    ui_overlay_close_all();      // Changing the screen closes the open panels
    ui_show(s_pages[s_page], false);
    s_page = page;
    ui_show(s_pages[s_page], true);
    top_bar_page();
    page_refresh(&s_data);
}

// IC4 or heart rate lost while riding (pedalling just before): two low beeps. Not when the bike is left at the end.
static void lost_alert(const ui_data_t *d)
{
    static bool was_ic4 = false, was_hr = false;
    static float last_cadence = 0;
    const bool riding = last_cadence > 0;
    if (was_ic4 && !d->ic4_on && riding) Sound_lost();
    else if (was_hr && !d->hr_valid && d->ic4_on && riding) Sound_lost();
    was_ic4 = d->ic4_on;
    was_hr = d->hr_valid;
    if (d->ic4_on) last_cadence = d->cadence;
}

static void tick_cb(lv_timer_t *timer)
{
    data_update(&s_data);
    lost_alert(&s_data);
    Zone2_tick(&s_data);
    Intervals_tick(&s_data);
    Vo2_tick(&s_data);
    Lt1_tick(&s_data);
    top_bar_refresh(&s_data);
    page_refresh(&s_data);
    UiStore_poll((uint32_t)(s_data.now_us / 1000));
}

static lv_timer_t *s_tick_timer;

void Ui_create(void)
{
    UiStore_load();

    lv_obj_t *scr = lv_screen_active();
    lv_obj_clean(scr);
    lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(scr, false);

    top_bar_create(scr);
    for (int i = 0; i < PAGES; i++) {
        s_pages[i] = ui_container(scr, 0, UI_TOP, UI_W, UI_CONTENT_H);
        lv_obj_set_hidden(s_pages[i], true);
    }
    Connections_create(s_pages[0]);
    Zone2_create(s_pages[1]);
    Intervals_create(s_pages[2]);
    Vo2_create(s_pages[3]);
    Lt1_create(s_pages[4]);
    Zones_create(s_pages[5]);

    data_update(&s_data);
    s_page = 0;                  // Starts on the Connexions screen
    show_page(0);
    s_tick_timer = lv_timer_create(tick_cb, TICK_MS, NULL);
}

// The LVGL benchmark cleans the active screen: the UI timer must not touch the deleted objects. Overlays (layer top)
// and toast hidden (the benchmark uses the layer top too), pending settings saved. Back to the UI with 'restart'.
void Ui_showPage(int page)
{
    if (s_tick_timer == NULL || page < 0 || page >= PAGES) return;
    const int64_t t0 = esp_timer_get_time();
    show_page(page);
    lv_refr_now(NULL);   // Drawn and sent now: time of a screen change as with the › button
    printf("Screen %d drawn in %d ms\n", page, (int)((esp_timer_get_time() - t0) / 1000));
}

void Ui_stop(void)
{
    if (s_tick_timer == NULL) return;
    lv_timer_delete(s_tick_timer);
    s_tick_timer = NULL;
    ui_overlay_close_all();
    ui_toast_hide();
    UiStore_flush();
}
