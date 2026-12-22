// Styles and widgets shared by the screens (see ui_style.h)
#include "ui_style.h"
#include "ui_sound.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

const uint32_t HR_COLORS[5] = {C_Z1, C_Z2, C_Z3, C_Z4, C_Z5};
const uint32_t CADENCE_COLORS[5] = {C_Z5, C_Z4, C_Z3, C_Z2, C_VIOLET};
const int CADENCE_BOUNDS[6] = {40, 70, 80, 95, 105, 130};

// =============================================================================================================
// Basic objects
// =============================================================================================================

lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, text);
    return label;
}

lv_obj_t *ui_label_c(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int x, int y, int w, const char *text)
{
    lv_obj_t *label = ui_label(parent, font, color, text);
    lv_obj_set_width(label, w);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_pos(label, x, y);
    return label;
}

void ui_set_text(lv_obj_t *label, const char *text)
{
    const char *current = lv_label_get_text(label);
    if (current == NULL || strcmp(current, text) != 0) lv_label_set_text(label, text);
}

void ui_set_color(lv_obj_t *label, uint32_t color)
{
    const lv_color_t c = lv_color_hex(color);
    if (!lv_color_eq(lv_obj_get_style_text_color(label, LV_PART_MAIN), c)) lv_obj_set_style_text_color(label, c, 0);
}

void ui_set_bg(lv_obj_t *obj, uint32_t color)
{
    const lv_color_t c = lv_color_hex(color);
    if (!lv_color_eq(lv_obj_get_style_bg_color(obj, LV_PART_MAIN), c)) lv_obj_set_style_bg_color(obj, c, 0);
}

void ui_show(lv_obj_t *obj, bool show)
{
    if (lv_obj_is_hidden(obj) == show) lv_obj_set_hidden(obj, !show);
}

lv_obj_t *ui_rect(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius)
{
    lv_obj_t *r = lv_obj_create(parent);
    lv_obj_remove_style_all(r);
    lv_obj_set_clickable(r, false);
    lv_obj_set_scrollable(r, false);
    lv_obj_set_size(r, w, h);
    lv_obj_set_pos(r, x, y);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(r, lv_color_hex(color), 0);
    lv_obj_set_style_radius(r, radius, 0);
    return r;
}

lv_obj_t *ui_container(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_remove_style_all(c);
    lv_obj_set_clickable(c, false);
    lv_obj_set_scrollable(c, false);
    lv_obj_set_size(c, w, h);
    lv_obj_set_pos(c, x, y);
    return c;
}

void ui_mmss(char *out, size_t size, float seconds)
{
    int s = seconds > 0 ? (int)lroundf(seconds) : 0;
    if (s >= 3600) snprintf(out, size, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else snprintf(out, size, "%d:%02d", s / 60, s % 60);
}

// =============================================================================================================
// Buttons
// =============================================================================================================

struct click_t { ui_click_cb_t cb; void *arg; };

static void click_event(lv_event_t *e)
{
    const click_t *c = (const click_t *)lv_event_get_user_data(e);
    if (c && c->cb) {
        Sound_click();
        c->cb(c->arg);
    }
}

static void on_click(lv_obj_t *obj, ui_click_cb_t cb, void *arg)
{
    if (cb == NULL) return;
    click_t *c = (click_t *)lv_malloc(sizeof(click_t));   // Widgets live as long as the program
    c->cb = cb;
    c->arg = arg;
    lv_obj_add_event_cb(obj, click_event, LV_EVENT_CLICKED, c);
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, int h, const lv_font_t *font, uint32_t bg, uint32_t fg)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_scrollable(b, false);
    lv_obj_set_clickable(b, true);
    lv_obj_set_height(b, h);
    lv_obj_set_style_radius(b, h / 2, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
    lv_obj_set_style_pad_hor(b, 14, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_70, LV_STATE_PRESSED);   // Visible feedback on the resistive screen
    // Taps a little outside the button still count (resistive touch: ≥ 44 px targets)
    lv_obj_set_ext_click_area(b, 4);
    lv_obj_t *label = ui_label(b, font, fg, text);
    lv_obj_center(label);
    return b;
}

lv_obj_t *ui_pill(lv_obj_t *parent, const char *text, uint32_t bg, int h, const lv_font_t *font, ui_click_cb_t cb, void *arg)
{
    lv_obj_t *b = button(parent, text, h, font, bg, 0x000000);
    lv_obj_set_width(b, LV_SIZE_CONTENT);
    on_click(b, cb, arg);
    return b;
}

lv_obj_t *ui_ghost(lv_obj_t *parent, const char *text, int h, const lv_font_t *font, ui_click_cb_t cb, void *arg)
{
    lv_obj_t *b = button(parent, text, h, font, C_BTN2, C_TEXT);
    lv_obj_set_width(b, LV_SIZE_CONTENT);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(C_OFF), 0);
    on_click(b, cb, arg);
    return b;
}

lv_obj_t *ui_round(lv_obj_t *parent, const char *text, int w, int h, ui_click_cb_t cb, void *arg)
{
    lv_obj_t *b = button(parent, text, h, &font_txt_24, C_PM, C_TEXT);
    lv_obj_set_width(b, w);
    lv_obj_set_style_pad_hor(b, 0, 0);
    on_click(b, cb, arg);
    return b;
}

void ui_button_set(lv_obj_t *btn, const char *text, uint32_t bg)
{
    ui_set_text(lv_obj_get_child(btn, 0), text);
    ui_set_bg(btn, bg);
}

lv_obj_t *ui_click_area(lv_obj_t *parent, int x, int y, int w, int h, ui_click_cb_t cb, void *arg)
{
    lv_obj_t *a = lv_obj_create(parent);
    lv_obj_remove_style_all(a);
    lv_obj_set_scrollable(a, false);
    lv_obj_set_clickable(a, true);
    lv_obj_set_size(a, w, h);
    lv_obj_set_pos(a, x, y);
    lv_obj_set_style_bg_color(a, lv_color_hex(C_TEXT), 0);
    lv_obj_set_style_bg_opa(a, LV_OPA_20, LV_STATE_PRESSED);
    on_click(a, cb, arg);
    return a;
}

// =============================================================================================================
// Arcs and gauges
// =============================================================================================================

static int norm_angle(float a)
{
    int v = (int)lroundf(a) % 360;
    return v < 0 ? v + 360 : v;
}

lv_obj_t *ui_arc(lv_obj_t *parent, int cx, int cy, int r, int w, uint32_t color, float a0, float a1)
{
    lv_obj_t *arc = lv_arc_create(parent);
    lv_obj_remove_style_all(arc);   // No knob, no indicator: only the background arc
    lv_obj_set_clickable(arc, false);
    lv_obj_set_scrollable(arc, false);
    const int size = 2 * r + w;     // The arc is drawn inside its box: its centre line is at radius r
    lv_obj_set_size(arc, size, size);
    lv_obj_set_pos(arc, cx - size / 2, cy - size / 2);
    lv_obj_set_style_arc_width(arc, w, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(arc, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(arc, true, LV_PART_MAIN);
    ui_arc_set(arc, a0, a1);
    return arc;
}

void ui_arc_set(lv_obj_t *arc, float a0, float a1)
{
    if (a1 - a0 >= 359.5f) lv_arc_set_bg_angles(arc, 0, 360);
    else lv_arc_set_bg_angles(arc, norm_angle(a0), norm_angle(a1));
}

void ui_gauge_point(int cx, int cy, float angle_deg, float r, int *x, int *y)
{
    const float rad = angle_deg * (float)M_PI / 180.0f;
    *x = cx + (int)lroundf(r * cosf(rad));
    *y = cy + (int)lroundf(r * sinf(rad));
}

#define GAUGE_R    70
#define GAUGE_W    10
#define DOT_SIZE   18

void ui_gauge_create(ui_gauge_t *g, lv_obj_t *parent, int cx, int cy, const uint32_t colors[5])
{
    memset(g, 0, sizeof(*g));
    g->cx = cx;
    g->cy = cy;
    g->colors = colors;
    for (int i = 0; i < GAUGE_SEGMENTS; i++) {
        const float a0 = calc_seg_start(i);
        ui_arc(parent, cx, cy, GAUGE_R, GAUGE_W, colors[i], a0, a0 + 50);
    }
    g->dot = lv_obj_create(parent);
    lv_obj_remove_style_all(g->dot);
    lv_obj_set_clickable(g->dot, false);
    lv_obj_set_scrollable(g->dot, false);
    lv_obj_set_size(g->dot, DOT_SIZE, DOT_SIZE);
    lv_obj_set_style_radius(g->dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(g->dot, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g->dot, 3, 0);
    lv_obj_set_style_border_color(g->dot, lv_color_hex(C_BG), 0);
    lv_obj_set_hidden(g->dot, true);
    g->dot_x = g->dot_y = -1;
}

int ui_gauge_set(ui_gauge_t *g, const int bounds[6], float v, bool valid)
{
    if (!valid) {
        ui_show(g->dot, false);
        g->dot_x = g->dot_y = -1;
        return 0;
    }
    const int seg = calc_gauge_segment(bounds, v);
    int x, y;
    ui_gauge_point(g->cx, g->cy, calc_gauge_angle(bounds, v), GAUGE_R, &x, &y);
    if (x != g->dot_x || y != g->dot_y) {
        lv_obj_set_pos(g->dot, x - DOT_SIZE / 2, y - DOT_SIZE / 2);
        g->dot_x = x;
        g->dot_y = y;
    }
    if (g->colors[seg] != g->dot_color || lv_obj_is_hidden(g->dot)) {
        g->dot_color = g->colors[seg];
        lv_obj_set_style_bg_color(g->dot, lv_color_hex(g->dot_color), 0);
    }
    ui_show(g->dot, true);
    return seg;
}

// =============================================================================================================
// Overlays
// =============================================================================================================

#define MAX_OVERLAYS 8
static lv_obj_t *s_overlays[MAX_OVERLAYS];
static int s_overlay_count = 0;

lv_obj_t *ui_overlay_create(void)
{
    lv_obj_t *o = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(o);
    lv_obj_set_scrollable(o, false);
    lv_obj_set_clickable(o, true);   // Taps do not reach the screen below
    lv_obj_set_size(o, UI_W, UI_CONTENT_H);
    lv_obj_set_pos(o, 0, UI_TOP);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(C_BG), 0);
    lv_obj_set_hidden(o, true);
    if (s_overlay_count < MAX_OVERLAYS) s_overlays[s_overlay_count++] = o;
    return o;
}

void ui_overlay_open(lv_obj_t *o) { ui_show(o, true); lv_obj_move_foreground(o); }
void ui_overlay_close(lv_obj_t *o) { ui_show(o, false); }

void ui_overlay_close_all(void)
{
    for (int i = 0; i < s_overlay_count; i++) ui_show(s_overlays[i], false);
}

static lv_obj_t *s_toast;
static lv_timer_t *s_toast_timer;

static void toast_end(lv_timer_t *t)
{
    ui_show(s_toast, false);
    lv_timer_pause(t);
}

void ui_toast_hide(void)
{
    if (s_toast == NULL) return;
    ui_show(s_toast, false);
    lv_timer_pause(s_toast_timer);
}

void ui_toast(const char *text)
{
    if (s_toast == NULL) {
        s_toast = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(s_toast);
        lv_obj_set_clickable(s_toast, false);
    lv_obj_set_scrollable(s_toast, false);
        lv_obj_set_size(s_toast, 360, LV_SIZE_CONTENT);
        lv_obj_set_pos(s_toast, 60, 230);
        lv_obj_set_style_bg_opa(s_toast, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(s_toast, lv_color_hex(C_PM), 0);
        lv_obj_set_style_radius(s_toast, 8, 0);
        lv_obj_set_style_pad_ver(s_toast, 10, 0);
        lv_obj_set_style_pad_hor(s_toast, 14, 0);
        lv_obj_t *l = ui_label(s_toast, &font_txt_15, C_TEXT, "");
        lv_obj_set_width(l, lv_pct(100));
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        s_toast_timer = lv_timer_create(toast_end, 3000, NULL);
    }
    lv_label_set_text(lv_obj_get_child(s_toast, 0), text);
    ui_show(s_toast, true);
    lv_obj_move_foreground(s_toast);
    lv_timer_reset(s_toast_timer);
    lv_timer_resume(s_toast_timer);
}

// =============================================================================================================
// Settings panel
// =============================================================================================================

struct step_t { ui_step_cb_t cb; int field; int dir; };

static void step_click(void *arg)
{
    const step_t *s = (const step_t *)arg;
    s->cb(s->field, s->dir);
}

static void *step_arg(ui_step_cb_t cb, int field, int dir)
{
    step_t *s = (step_t *)lv_malloc(sizeof(step_t));
    s->cb = cb;
    s->field = field;
    s->dir = dir;
    return s;
}

void ui_settings_create(ui_settings_t *s, const char *title, const char *const *labels, int count,
                        const char *note, ui_step_cb_t step, ui_click_cb_t ok)
{
    memset(s, 0, sizeof(*s));
    s->count = count;
    s->panel = ui_overlay_create();
    lv_obj_t *p = s->panel;

    lv_obj_t *t = ui_label(p, &font_bold_20, C_TEXT, title);
    lv_obj_set_pos(t, 14, 14);
    lv_obj_t *b = ui_pill(p, "OK", C_OK, 38, &font_bold_17, ok, NULL);
    lv_obj_set_style_pad_hor(b, 20, 0);
    lv_obj_align(b, LV_ALIGN_TOP_RIGHT, -14, 7);

    // 2 columns × 3 rows of 62 px, gap 8 × 12 (3 columns above 6 settings)
    if (count > 9) count = s->count = 9;
    const int cols = count > 6 ? 3 : 2;
    const int col_w = (UI_W - 28 - 12 * (cols - 1)) / cols;
    const int btn_w = cols == 3 ? 40 : 44;
    for (int i = 0; i < count; i++) {
        const int x = 14 + (i % cols) * (col_w + 12), y = 52 + (i / cols) * 70;
        ui_rect(p, x, y, col_w, 1, C_LINE2, 0);
        lv_obj_t *l = ui_label(p, &font_txt_14, C_LABEL, labels[i]);
        lv_obj_set_pos(l, x, y + 3);
        lv_obj_t *minus = ui_round(p, "\xE2\x88\x92", btn_w, 40, step_click, step_arg(step, i, -1));   // −
        lv_obj_set_pos(minus, x, y + 22);
        lv_obj_t *plus = ui_round(p, "+", btn_w, 40, step_click, step_arg(step, i, +1));
        lv_obj_set_pos(plus, x + col_w - btn_w, y + 22);
        s->value[i] = ui_label_c(p, &font_num_26, C_TEXT, x + btn_w, y + 26, col_w - 2 * btn_w, "");
    }
    if (note) {
        lv_obj_t *n = ui_label(p, &font_txt_13, C_DIM, note);
        if (cols == 2 && count % 2) {   // Odd number of settings: the note fills the free cell
            lv_obj_set_width(n, col_w);
            lv_obj_set_pos(n, 14 + col_w + 12, 52 + (count / 2) * 70 + 4);
        } else {
            lv_obj_set_width(n, UI_W - 28);
            lv_obj_set_pos(n, 14, 52 + 3 * 70 - 2);
        }
    }
}
