// Settings and LT1 tests of the user interface, saved in flash (§ 5): NVS partition "nvs_ui".
// Written only when a value changed, UI_STORE_DELAY_MS after the last change (fewer flash writes).
#ifndef _UI_STORE_H_
#define _UI_STORE_H_

    #include <stdint.h>
    #include <stdbool.h>
    #include "ui_calc.h"

    #ifdef __cplusplus
        extern "C" {
    #endif

    #define UI_STORE_DELAY_MS  2000
    #define LT1_HISTORY        10

    typedef struct {
        int64_t date;               // time_t, 0: unknown (clock not set)
        int16_t hr_lt1, p_lt1, hr_lt2, p_lt2;   // 0: no result
    } lt1_record_t;

    typedef struct {
        int64_t date;
        uint8_t count;
        lt1_stage_t stages[LT1_MAX_STAGES];
        float alpha_hi, alpha_lo;   // Bounds used by this test
    } lt1_last_t;

    typedef struct {
        int zones[HR_ZONES];        // Z1..Z5
        iv_settings_t iv;
        lt1_settings_t lt1;
        vo2_settings_t vo2;
        uint8_t history_count;      // history[0]: latest
        lt1_record_t history[LT1_HISTORY];
        lt1_last_t last;            // Stages of the latest test
    } ui_store_t;

    extern ui_store_t g_ui_store;

    void UiStore_load(void);                    // Defaults, then what is saved
    void UiStore_changed(void);                 // Something changed: saved a little later
    void UiStore_poll(uint32_t now_ms);         // LVGL loop: writes when due
    void UiStore_flush(void);                   // Writes a pending change now
    void UiStore_addTest(const lt1_record_t *rec, const lt1_last_t *last);   // Saved at once

    #ifdef __cplusplus
    }
    #endif

#endif
