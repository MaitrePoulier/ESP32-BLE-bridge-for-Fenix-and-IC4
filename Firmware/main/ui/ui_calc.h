// Calculations of the user interface: pure functions, no LVGL, no ESP-IDF (tested on the PC: test/host/test_ui_calc.c).
// References (§): Firmware/INSTRUCTIONS_CLAUDE_CODE_UI.md
#ifndef _UI_CALC_H_
#define _UI_CALC_H_

    #include <stdint.h>
    #include <stdbool.h>

    #ifdef __cplusplus
        extern "C" {
    #endif

    // ----------------------------------------------------------------------------------------------------------
    // Segmented gauge (§ 6.1): 270°, 5 segments of 50° separated by 4°, LVGL angles (0° = 3 o'clock, clockwise)
    // ----------------------------------------------------------------------------------------------------------
    #define GAUGE_SEGMENTS 5
    float calc_seg_start(int i);                                  // 135 + 54 i + 2
    int calc_gauge_segment(const int bounds[6], float v);         // 0..4
    float calc_gauge_angle(const int bounds[6], float v);         // Degrees, 137..401

    // ----------------------------------------------------------------------------------------------------------
    // Heart rate zones (§ 6.2, 6.3): Z[0..4] = start of zones 1..5
    // ----------------------------------------------------------------------------------------------------------
    #define HR_ZONES 5
    void calc_hr_bounds(const int Z[HR_ZONES], int bounds[6]);   // [Z1..Z5, max(200, Z5 + 25)]
    int calc_hr_zone(const int Z[HR_ZONES], int hr);              // 1..5
    bool calc_zone_edit(int Z[HR_ZONES], int k, int delta);       // k 0..4; false: refused (Z unchanged)
    int calc_apply_lt1(const int Z[HR_ZONES], int hr_lt1);        // § 6.10: new start of zone 3

    // ----------------------------------------------------------------------------------------------------------
    // Zone 2 session (§ 6.4)
    // ----------------------------------------------------------------------------------------------------------
    // Cardiac drift (%) of samples (P, HR) taken every 5 s. false: fewer than 2 samples in a half.
    bool calc_drift(const uint16_t *p, const uint16_t *hr, int n, float *drift_pct);
    // Mean W/bpm = ΣP / ΣHR. false: no sample.
    bool calc_mean_wpb(const uint16_t *p, const uint16_t *hr, int n, float *wpb);

    // ----------------------------------------------------------------------------------------------------------
    // α1 bar (§ 6.5): x (0..width) of the marker, α1 = 1.2 left, 0.3 right
    // ----------------------------------------------------------------------------------------------------------
    float calc_alpha_bar_x(float alpha1, float width);

    // ----------------------------------------------------------------------------------------------------------
    // RR intervals (§ 6.6): real-time correction and 2 minute window
    // ----------------------------------------------------------------------------------------------------------
    #define RR_RING        512        // Intervals kept (2 min at 200 bpm: 400)
    #define RR_WINDOW_MS   120000
    #define RR_MEDIAN_N    11
    // Input checks (measured on a ride with the HRM 600, 2026-12-21): when the strap loses the signal it sends
    // frames without RR, then wrong RR for a while, often whole runs of doubled intervals that a median of the
    // neighbours lets through. Two checks against that:
    #define RR_HR_TOL      0.20f      // RR off by more than 20 % from 60000 / (heart rate of its frame): deleted
    #define RR_GAP_MS      5000       // RR received less than 5 s before or after a frame without RR: deleted
    #define RR_QUEUE       32         // Intervals held RR_GAP_MS before going to the correction (5 s at 200 bpm: 17)
    #define ALPHA_ART_MAX  5.0f       // α1 reliable up to that % of corrected or deleted intervals in its window
    typedef struct { uint32_t t_ms; uint16_t rr; uint8_t hr; uint8_t bad; } rr_in_t;
    typedef struct {
        uint16_t rr[RR_RING];          // Intervals, ms (ring)
        uint8_t corrected[RR_RING];    // RR_OK, RR_CORRECTED, RR_DELETED (kept for the time and the artifact rate)
        uint32_t count;                // Intervals written since the reset (index of the next = count % RR_RING)
        uint16_t pending;              // Short interval waiting for the next one (possible extra beat), 0: none
        rr_in_t queue[RR_QUEUE];       // Input waiting RR_GAP_MS (oldest first)
        int queue_n;
        uint32_t gap_until_ms;         // Intervals received before that time are deleted (after a frame without RR)
        bool gap_seen;
    } rr_proc_t;
    enum { RR_OK = 0, RR_CORRECTED = 1, RR_DELETED = 2 };

    void rr_reset(rr_proc_t *p);
    // One frame of the strap, in arrival order: t_ms reception time, rr_ms one interval (0: frame without RR, the
    // strap lost the signal), hr heart rate of the frame (0: unknown). Goes to rr_add RR_GAP_MS later.
    void rr_input(rr_proc_t *p, uint32_t t_ms, uint16_t rr_ms, uint8_t hr);
    // One interval to the correction; bad: deleted (counted as an artifact, out of the series)
    void rr_add_checked(rr_proc_t *p, uint16_t rr_ms, bool bad);
    void rr_add(rr_proc_t *p, uint16_t rr_ms);                    // rr_add_checked(p, rr_ms, false)
    // Last 2 minutes of intervals (oldest first, deleted ones left out) into out (RR_RING); returns their number.
    // *artifacts_pct: % of corrected or deleted intervals in that window.
    int rr_window(const rr_proc_t *p, float *out, float *artifacts_pct);

    // ----------------------------------------------------------------------------------------------------------
    // DFA α1 (§ 6.7). scratch: n floats. false: too few intervals (n < DFA_MIN_BEATS).
    // ----------------------------------------------------------------------------------------------------------
    #define DFA_MIN_BEATS 64
    bool calc_dfa_alpha1(const float *rr, int n, float *scratch, float *alpha1);

    // ----------------------------------------------------------------------------------------------------------
    // Intervals at threshold (§ 6.11)
    // ----------------------------------------------------------------------------------------------------------
    typedef enum { IV_IDLE = 0, IV_EASY, IV_UP, IV_ZONE, IV_REST, IV_DONE } iv_state_t;
    typedef struct {
        int warm_s, high_s, rest_s, cycles, hr_lo, hr_hi;         // Settings
    } iv_settings_t;
    typedef struct {
        iv_state_t state;
        float t;            // Time in the current state (s)
        float t_zone;       // Time in the band in this cycle (UP, ZONE)
        float total;        // Since "Démarrer"
        int cycle;          // 1..cycles
    } iv_t;
    void iv_start(iv_t *iv);                                      // → EASY
    void iv_stop(iv_t *iv);                                       // → IDLE
    void iv_tick(iv_t *iv, const iv_settings_t *s, float dt, bool hr_valid, int hr);
    bool iv_in_band(const iv_settings_t *s, bool hr_valid, int hr);

    // ----------------------------------------------------------------------------------------------------------
    // LT1 test (§ 6.8, 6.9)
    // ----------------------------------------------------------------------------------------------------------
    #define LT1_WARM_S       600
    #define LT1_SETTLE_S     60          // First minute of a stage: ignored
    #define LT1_MIN_SAMPLES  12          // Stage kept at the stop if at least that many samples (60 s)
    #define LT1_LOW_STOP     6           // α1 below the low bound that many times in a row (30 s): stop
    #define LT1_MAX_STAGES   30
    #define LT1_MIN_RELIABLE 6           // Stage used if at least that many reliable α1 (art <= ALPHA_ART_MAX: 30 s)

    typedef enum { LT1_IDLE = 0, LT1_WARM, LT1_STAGE, LT1_DONE } lt1_state_t;
    typedef enum { STAGE_USED = 0, STAGE_EXCLUDED, STAGE_OUT_OF_RANGE } stage_status_t;

    typedef struct {
        int first_w, inc_w, dur_s;
        float alpha_hi, alpha_lo;
    } lt1_settings_t;

    typedef struct {
        float alpha, hr, p;         // Averages of the reliable α1 of the stage (art <= ALPHA_ART_MAX)
        float art;                  // Average artifacts of all the α1 of the stage
        uint8_t status;             // stage_status_t (set by lt1_compute)
        uint8_t number;             // 1..
        uint8_t reliable;           // Number of reliable α1 (in the padding: the NVS size does not change)
    } lt1_stage_t;

    typedef struct {
        bool valid;
        int hr_lt1, p_lt1, hr_lt2, p_lt2;
    } lt1_result_t;

    typedef struct {
        lt1_state_t state;
        float t;                    // Time in the warm-up or in the stage (s)
        int stage;                  // Current stage, 1..
        // Accumulator of the current stage
        int n; float sum_alpha, sum_hr, sum_p;     // Reliable α1
        int n_all; float sum_art;                  // All α1
        int low_count;              // Consecutive α1 below the low bound
        int stage_count;
        lt1_stage_t stages[LT1_MAX_STAGES];
    } lt1_t;

    void lt1_start(lt1_t *t);
    // Advances the clock; true when a stage was just closed
    bool lt1_tick(lt1_t *t, const lt1_settings_t *s, float dt);
    // α1 computed (every 5 s): accumulated after the first minute of a stage if reliable (art <= ALPHA_ART_MAX;
    // an unreliable α1 counts neither for the averages nor for the stop). true: stop asked (α1 low for 30 s).
    bool lt1_sample(lt1_t *t, const lt1_settings_t *s, float alpha1, float hr, float p, float art);
    void lt1_stop(lt1_t *t);                                      // Keeps the current stage if ≥ 12 samples → DONE
    float lt1_target_w(const lt1_t *t, const lt1_settings_t *s);  // Target power (0 when idle or done)
    float lt1_stage_art(const lt1_t *t);                          // Mean artifacts of the current stage so far
    // Status of every stage (excluded: fewer than LT1_MIN_RELIABLE reliable α1), regression (§ 6.9)
    void lt1_compute(lt1_stage_t *stages, int n, float alpha_hi, float alpha_lo, lt1_result_t *r);

    // ----------------------------------------------------------------------------------------------------------
    // Target alerts (buzzer): a value below, in or above its target range (Garmin-like alerts)
    // ----------------------------------------------------------------------------------------------------------
    typedef enum { BAND_BELOW = -1, BAND_IN = 0, BAND_ABOVE = 1, BAND_UNKNOWN = 2 } band_pos_t;
    typedef enum { ALERT_NONE = 0, ALERT_REACHED, ALERT_ABOVE, ALERT_BELOW } alert_t;
    typedef struct {
        int8_t state;       // band_pos_t announced last (BAND_UNKNOWN: nothing yet)
        int8_t pending;     // Position being confirmed
        float held;         // Time the pending position has lasted (s)
        float since;        // Time since the last alert out of the range (s)
    } band_alert_t;
    void band_alert_reset(band_alert_t *a, band_pos_t state);
    // pos: position now (BAND_UNKNOWN: no value, nothing confirmed). A position is announced once it has lasted
    // hold_s; out of the range, the alert is repeated every repeat_s.
    alert_t band_alert_update(band_alert_t *a, band_pos_t pos, float dt, float hold_s, float repeat_s);
    band_pos_t band_pos(float v, float lo, float hi);

    // Linear least squares y = m x + b. false: fewer than 2 points or all x equal.
    bool calc_linfit(const float *x, const float *y, int n, float *m, float *b);

    #ifdef __cplusplus
    }
    #endif

#endif
