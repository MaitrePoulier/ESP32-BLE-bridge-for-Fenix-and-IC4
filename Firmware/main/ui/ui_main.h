// User interface of the IC4 Bridge (Firmware/INSTRUCTIONS_CLAUDE_CODE_UI.md): 6 screens changed by the ‹ › buttons of
// the top bar, Connexions → Zone 2 → Seuil → VO₂ max → Test LT1 → Zones de FC (loop). LVGL loop only.
#ifndef _UI_MAIN_H_
#define _UI_MAIN_H_

    #include <stdbool.h>
    #include <stdint.h>

    #ifdef __cplusplus
        extern "C" {
    #endif

    void Ui_create(void);                                  // After lv_init and the input device
    void Ui_stop(void);                                    // Before the screen is given to something else (benchmark)
    void Ui_showPage(int page);                            // 0 Connexions ... 5 Zones de FC (console: ui page)
    // VO₂ max screen from the console (tests, pictures): 0 start/stop, 1 pause, 2 skip, 3 settings, 4 summary,
    // 5 close the panels, 6 example session (4 efforts, done)
    void Vo2_action(int action);

    #ifdef __cplusplus
    }

    // ---- Shared by the screens (C++) ----
    #include "Bridge.h"
    #include "lvgl.h"

    struct ui_data_t {
        bridge_status_t b;          // Snapshot of the bridge
        int64_t now_us;
        float dt;                   // Seconds since the last tick
        bool ic4_on;                // IC4 connected and its data fresh
        bool power_valid; int power;
        bool cadence_valid; float cadence;
        bool hr_valid; int hr;      // HRM 600
        bool rr_ok;                 // RR intervals received recently
        bool alpha_valid; float alpha; float art;   // DFA α1 of the last 2 minutes, % of corrected RR
        bool alpha_new;             // α1 computed at this tick (every 5 s)
        int hr_bounds[6];           // Gauge bounds of the heart rate zones
    };

    // Screens: create (page: container of the content area, 480 × 279), tick (always), refresh (visible)
    void Connections_create(lv_obj_t *page);
    void Connections_refresh(const ui_data_t *d);
    void Zone2_create(lv_obj_t *page);
    void Zone2_tick(const ui_data_t *d);
    void Zone2_refresh(const ui_data_t *d);
    void Intervals_create(lv_obj_t *page);
    void Intervals_tick(const ui_data_t *d);
    void Intervals_refresh(const ui_data_t *d);
    void Vo2_create(lv_obj_t *page);
    void Vo2_tick(const ui_data_t *d);
    void Vo2_refresh(const ui_data_t *d);
    void Lt1_create(lv_obj_t *page);
    void Lt1_tick(const ui_data_t *d);
    void Lt1_refresh(const ui_data_t *d);
    void Zones_create(lv_obj_t *page);
    void Zones_refresh(const ui_data_t *d);
    #endif

#endif
