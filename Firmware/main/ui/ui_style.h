// Styles and widgets shared by the screens (Garmin look, § 2). LVGL loop only.
#ifndef _UI_STYLE_H_
#define _UI_STYLE_H_

    #include "lvgl.h"
    #include "fonts/ui_fonts.h"
    #include "ui_calc.h"

    // ---- Colours (§ 2) ----
    #define C_BG          0x000000
    #define C_LINE        0x444441   // Separators
    #define C_LINE2       0x2C2C2A   // Secondary lines
    #define C_TEXT        0xFFFFFF
    #define C_LABEL       0xB4B2A9
    #define C_DIM         0x888780
    #define C_OFF         0x5F5E5A   // Page dots of the other screens, button borders
    #define C_BTN2        0x1C1C1C   // Secondary buttons
    #define C_PM          0x2C2C2A   // − / + buttons
    #define C_Z1          0xD8D4DE
    #define C_Z2          0x1E7FD6
    #define C_Z3          0x3DBE5B
    #define C_Z4          0xF7A13A
    #define C_Z5          0xF0504F
    #define C_VIOLET      0x7B4FE0
    #define C_OK          C_Z3
    #define C_BUSY        C_Z4
    #define C_ERROR       C_Z5

    // ---- Layout ----
    #define UI_W          480
    #define UI_H          320
    #define UI_TOP        41         // Content: y 41 to 320
    #define UI_CONTENT_H  (UI_H - UI_TOP)

    // Positions of the mockup (CSS): y of a label whose CSS line box starts at top, with line height lh.
    // Text fonts: their LVGL line height is close to the CSS one. Digit fonts (font_num_*): only the digits are
    // in the font, the label starts at the top of the digits (CSS: 0.3 em below the top of the content area).
    static inline int y_txt(int top, float lh, const lv_font_t *f) { return top + (int)((lh - f->line_height) / 2); }
    static inline int y_num(int top, float lh, int size) { return top + (int)((lh - 1.2f * size) / 2 + 0.3f * size); }

    extern const uint32_t HR_COLORS[5];
    extern const uint32_t CADENCE_COLORS[5];
    extern const int CADENCE_BOUNDS[6];

    // ---- Basic objects ----
    lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text);
    // Label of a fixed width, text centred (x: left edge)
    lv_obj_t *ui_label_c(lv_obj_t *parent, const lv_font_t *font, uint32_t color, int x, int y, int w, const char *text);
    void ui_set_text(lv_obj_t *label, const char *text);          // Only if it changed
    void ui_set_color(lv_obj_t *label, uint32_t color);           // Text colour
    void ui_set_bg(lv_obj_t *obj, uint32_t color);
    void ui_show(lv_obj_t *obj, bool show);
    lv_obj_t *ui_rect(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius);
    lv_obj_t *ui_container(lv_obj_t *parent, int x, int y, int w, int h);   // Transparent, not scrollable
    void ui_mmss(char *out, size_t size, float seconds);           // "4:00"

    // ---- Buttons ----
    typedef void (*ui_click_cb_t)(void *arg);
    // Pill (coloured, black text), ghost (dark grey, white text, border), round − / +
    lv_obj_t *ui_pill(lv_obj_t *parent, const char *text, uint32_t bg, int h, const lv_font_t *font, ui_click_cb_t cb, void *arg);
    lv_obj_t *ui_ghost(lv_obj_t *parent, const char *text, int h, const lv_font_t *font, ui_click_cb_t cb, void *arg);
    lv_obj_t *ui_round(lv_obj_t *parent, const char *text, int w, int h, ui_click_cb_t cb, void *arg);
    void ui_button_set(lv_obj_t *btn, const char *text, uint32_t bg);
    // Transparent clickable area (e.g. "Terminer" cell)
    lv_obj_t *ui_click_area(lv_obj_t *parent, int x, int y, int w, int h, ui_click_cb_t cb, void *arg);

    // ---- Arcs and gauges (§ 6.1) ----
    // Arc of radius r (centre line) and width w, LVGL angles; rounded ends
    lv_obj_t *ui_arc(lv_obj_t *parent, int cx, int cy, int r, int w, uint32_t color, float a0, float a1);
    void ui_arc_set(lv_obj_t *arc, float a0, float a1);            // a1 - a0 ≥ 360: full circle

    typedef struct {
        int cx, cy;
        const uint32_t *colors;
        lv_obj_t *dot;
        int dot_x, dot_y;          // Last position (-1: hidden)
        uint32_t dot_color;
    } ui_gauge_t;
    void ui_gauge_create(ui_gauge_t *g, lv_obj_t *parent, int cx, int cy, const uint32_t colors[5]);
    // valid false: dot hidden. Returns the segment (0..4) of v.
    int ui_gauge_set(ui_gauge_t *g, const int bounds[6], float v, bool valid);
    void ui_gauge_point(int cx, int cy, float angle_deg, float r, int *x, int *y);

    // ---- Overlays (§ 3.3): black panels over the content (y 41 to 320), closed when the screen changes ----
    lv_obj_t *ui_overlay_create(void);
    void ui_overlay_open(lv_obj_t *overlay);
    void ui_overlay_close(lv_obj_t *overlay);
    void ui_overlay_close_all(void);
    void ui_toast(const char *text);                               // 3 s message
    void ui_toast_hide(void);

    // ---- Settings panel: title + OK, grid of − value + (§ 4.3): 2 columns × 3 rows, 3 × 3 above 6 settings ----
    typedef void (*ui_step_cb_t)(int field, int dir);
    typedef struct {
        lv_obj_t *panel;
        lv_obj_t *value[9];
        int count;
    } ui_settings_t;
    void ui_settings_create(ui_settings_t *s, const char *title, const char *const *labels, int count,
                            const char *note, ui_step_cb_t step, ui_click_cb_t ok);

#endif
