// Screen 6, Zones de FC (§ 4.6, 6.3): − / + move the start of a zone by 1 bpm, the end of the previous one follows.
// The gauges of the other screens use the new bounds at once; saved in flash (ui_store).
#include "ui_main.h"
#include "ui_style.h"
#include "ui_store.h"

#include <stdio.h>

#define ROW_H 54

static const char *const ROLES[HR_ZONES] = {"Récupération", "Endurance", "Tempo", "Seuil", "Maximum"};
static lv_obj_t *s_values[HR_ZONES];

static void zone_step(void *arg)
{
    const int code = (int)(intptr_t)arg;           // zone * 2 + (1: +)
    if (calc_zone_edit(g_ui_store.zones, code / 2, (code & 1) ? 1 : -1)) {
        UiStore_changed();
        Zones_refresh(NULL);
    }
}

void Zones_create(lv_obj_t *page)
{
    for (int i = 0; i < HR_ZONES; i++) {
        const int y = 6 + i * ROW_H;
        ui_rect(page, 14, y + 8, 8, 38, HR_COLORS[i], 4);
        char text[16];
        snprintf(text, sizeof(text), "Zone %d", i + 1);
        lv_obj_t *l = ui_label(page, &font_bold_19, C_TEXT, text);
        lv_obj_set_pos(l, 34, y + 7);
        l = ui_label(page, &font_txt_14, C_LABEL, ROLES[i]);
        lv_obj_set_pos(l, 34, y + 29);

        lv_obj_t *minus = ui_round(page, "\xE2\x88\x92", 46, 44, zone_step, (void *)(intptr_t)(i * 2));   // −
        lv_obj_set_pos(minus, 238, y + 5);
        s_values[i] = ui_label_c(page, &font_num_30, C_TEXT, 296, y_num(y + 5, 44, 30), 112, "");
        lv_obj_t *plus = ui_round(page, "+", 46, 44, zone_step, (void *)(intptr_t)(i * 2 + 1));
        lv_obj_set_pos(plus, 420, y + 5);
    }
}

void Zones_refresh(const ui_data_t *d)
{
    const int *Z = g_ui_store.zones;
    char text[16];
    for (int i = 0; i < HR_ZONES; i++) {
        if (i < HR_ZONES - 1) snprintf(text, sizeof(text), "%d–%d", Z[i], Z[i + 1] - 1);
        else snprintf(text, sizeof(text), "%d +", Z[i]);
        ui_set_text(s_values[i], text);
    }
}
