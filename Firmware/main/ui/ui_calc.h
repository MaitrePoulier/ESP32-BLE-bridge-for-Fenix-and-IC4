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

    // ----------------------------------------------------------------------------------------------------------
    // VO₂max intervals (fixed time): driven by the clock and the power, the heart rate is only measured.
    // Ready → warm-up → [effort → recovery] × N → cool-down → done. A 10 s countdown ends the phase before each effort.
    // ----------------------------------------------------------------------------------------------------------
    #define VO2_MAX_CYCLES   8
    #define VO2_COUNTDOWN_S  10
    #define VO2_SURGE_S      20          // Warm-up surges at the effort power, at 6:00 and 8:00
    #define VO2_POWER_S      3.0f        // Live power: moving average over 3 s
    #define VO2_COLOR_S      10.0f       // Colour of the power: average over 10 s, only in the current phase
    #define VO2_LAST_S       60.0f       // Power of the last minute of an effort
    #define VO2_POWER_TOL    0.05f       // In the target: ±5 %
    #define VO2_HR_RECOVERY_S 60         // Heart rate 60 s after the end of an effort
    #define VO2_PRESETS      5

    typedef struct {
        int16_t warm_s, effort_s, rest_s, cool_s;
        int16_t p_effort, p_rest;        // W
        uint8_t cycles, hr_max;          // hr_max: reference, for the statistics only (≥ 90 %)
        uint8_t surges;                  // Warm-up surges on / off
        uint8_t reserved;
    } vo2_settings_t;
    void vo2_defaults(vo2_settings_t *s);                         // 10:00, 4:00, 3:00, 5:00, 260 W, 120 W, 4, 183, on
    typedef struct { uint8_t cycles; int16_t effort_s, rest_s; } vo2_preset_t;
    extern const vo2_preset_t VO2_PRESET[VO2_PRESETS];            // 4×4/3, 5×4/3, 6×4/3, 5×5/3, 8×2/2

    typedef enum { VO2_IDLE = 0, VO2_WARM, VO2_EFFORT, VO2_REST, VO2_COOL, VO2_DONE } vo2_state_t;
    typedef enum {
        VO2_EV_NONE = 0,
        VO2_EV_COUNT,                    // Countdown at 3, 2, 1 s
        VO2_EV_GO,                       // An effort starts
        VO2_EV_PHASE,                    // Another phase starts (recovery, cool-down)
        VO2_EV_SURGE,                    // A warm-up surge starts
        VO2_EV_SURGE_END,
        VO2_EV_DONE                      // End of the cool-down
    } vo2_event_t;

    typedef struct {
        float time_s;                    // Measured time (pauses excluded; ends early with "Passer")
        float p_time, p_sum;             // Power: time with a value, Σ P dt
        float hr_time, hr_sum;           // Heart rate: same
        uint8_t hr_peak;                 // Highest heart rate of the effort
        float t_hr90;                    // Time with HR ≥ 90 % of hr_max
        uint8_t hr_after;                // Heart rate 60 s after the end (0: not measured)
        float c_time, c_sum;             // Cadence: time with a value, Σ rpm dt
        float p_last;                    // Mean power of the last minute (the whole effort if shorter); 0: none
    } vo2_effort_t;

    // Moving average: n buckets of bucket_s seconds (time weighted)
    typedef struct {
        float sum[60], time[60];
        int n, head;
        float bucket_s, bucket_t;
    } vo2_win_t;

    typedef struct {
        vo2_state_t state;
        bool paused;
        float t;                         // Time in the phase (s)
        int cycle;                       // Effort / recovery number, 1..cycles
        float since_effort;              // Time since the end of the last effort (heart rate after 60 s); <0: none
        int effort_count;                // Efforts started
        vo2_effort_t efforts[VO2_MAX_CYCLES];
        vo2_win_t pw_show;               // Live power shown: VO2_POWER_S
        vo2_win_t pw_color;              // Its colour: VO2_COLOR_S, emptied at each phase change
        vo2_win_t pw_last;               // Last minute of the current effort
    } vo2_t;

    void vo2_init(vo2_t *v);                                      // Idle, empty (call once before use)
    void vo2_start(vo2_t *v);                                     // → warm-up
    // Advances the clock (nothing while paused) and measures. Returns the event of this tick (at most one).
    vo2_event_t vo2_tick(vo2_t *v, const vo2_settings_t *s, float dt, bool p_valid, float p, bool hr_valid, int hr,
                         bool cad_valid, float cad);
    void vo2_pause(vo2_t *v, bool paused);
    vo2_event_t vo2_skip(vo2_t *v, const vo2_settings_t *s);      // "Passer": next phase now
    void vo2_stop(vo2_t *v);                                      // → done, the statistics stay
    float vo2_phase_s(const vo2_t *v, const vo2_settings_t *s);   // Length of the current phase (s)
    float vo2_left_s(const vo2_t *v, const vo2_settings_t *s);    // Time left in the phase
    int vo2_countdown(const vo2_t *v, const vo2_settings_t *s);   // 10..1 before an effort, 0 otherwise
    bool vo2_surge(const vo2_t *v, const vo2_settings_t *s);      // A warm-up surge is on
    float vo2_target_w(const vo2_t *v, const vo2_settings_t *s);  // 0 when idle or done
    bool vo2_power(const vo2_t *v, float *p);                     // 3 s average; false: no value in the 3 s
    bool vo2_power_color(const vo2_t *v, float *p);               // 10 s average in the phase, for the colour; false: none
    band_pos_t vo2_power_band(float p, float target);             // ±5 %
    // Averages of an effort; false: no value
    bool vo2_effort_power(const vo2_effort_t *e, float *p);
    bool vo2_effort_hr(const vo2_effort_t *e, float *hr);
    bool vo2_effort_cadence(const vo2_effort_t *e, float *rpm);
    typedef struct {
        float t_hr90;                    // Total time ≥ 90 % of hr_max over the efforts
        float p_mean;                    // Mean power of the efforts (time weighted); 0: none
        float drop_pct;                  // (last − first) / first × 100; 0 with fewer than 2 efforts
        bool drop_valid;
    } vo2_totals_t;
    void vo2_totals(const vo2_t *v, vo2_totals_t *t);

    // Linear least squares y = m x + b. false: fewer than 2 points or all x equal.
    bool calc_linfit(const float *x, const float *y, int n, float *m, float *b);

    #ifdef __cplusplus
    }
    #endif

#endif
