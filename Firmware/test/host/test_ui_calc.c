// Host tests of main/ui/ui_calc.c, run on the PC (see README.md, "Host tests")
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "ui_calc.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define NEAR(a, b, tol) (fabs((double)(a) - (double)(b)) <= (tol))

// Deterministic Gaussian noise (LCG + Box-Muller)
static uint32_t s_seed = 12345;
static double uniform(void) { s_seed = s_seed * 1664525u + 1013904223u; return ((s_seed >> 8) + 0.5) / 16777216.0; }
static double gauss(void) { return sqrt(-2 * log(uniform())) * cos(2 * M_PI * uniform()); }

// ------------------------------------------------------------------------------------------------------------
static void test_gauge(void)
{
    const int Z[5] = {100, 118, 133, 150, 161};
    int B[6];
    calc_hr_bounds(Z, B);
    CHECK(B[5] == 200, "B5 %d", B[5]);
    CHECK(calc_gauge_segment(B, 90) == 0 && NEAR(calc_gauge_angle(B, 90), 137, 1e-4), "below Z1");
    CHECK(calc_gauge_segment(B, 118) == 1 && NEAR(calc_gauge_angle(B, 118), 191, 1e-4), "start of zone 2");
    CHECK(NEAR(calc_gauge_angle(B, 125.5), 191 + 25, 1e-3), "middle of zone 2: %f", calc_gauge_angle(B, 125.5));
    CHECK(calc_gauge_segment(B, 250) == 4 && NEAR(calc_gauge_angle(B, 250), 137 + 216 + 50, 1e-4), "above max");
    const int C[6] = {40, 70, 80, 95, 105, 130};
    CHECK(calc_gauge_segment(C, 90) == 2, "cadence 90: segment %d", calc_gauge_segment(C, 90));
    CHECK(NEAR(calc_seg_start(4) + 50, 403, 1e-4), "end of the gauge");

    CHECK(calc_hr_zone(Z, 90) == 1 && calc_hr_zone(Z, 117) == 1 && calc_hr_zone(Z, 118) == 2, "zones 1-2");
    CHECK(calc_hr_zone(Z, 160) == 4 && calc_hr_zone(Z, 161) == 5, "zones 4-5");

    int E[5] = {100, 118, 133, 150, 161};
    CHECK(!calc_zone_edit(E, 1, -17), "Z2 too close to Z1");
    CHECK(calc_zone_edit(E, 1, -16) && E[1] == 102, "Z2 = Z1 + 2");
    CHECK(!calc_zone_edit(E, 1, -1), "Z2 below Z1 + 2");
    CHECK(calc_zone_edit(E, 4, 59) && E[4] == 220 && !calc_zone_edit(E, 4, 1), "Z5 max 220");
    int F[5] = {41, 43, 133, 150, 161};
    CHECK(calc_zone_edit(F, 0, -1) && F[0] == 40 && !calc_zone_edit(F, 0, -1), "Z1 min 40");

    CHECK(calc_apply_lt1(Z, 147) == 147, "LT1 147");
    CHECK(calc_apply_lt1(Z, 110) == 120 && calc_apply_lt1(Z, 170) == 148, "LT1 clamped");

    CHECK(NEAR(calc_alpha_bar_x(1.5f, 420), 0, 1e-4) && NEAR(calc_alpha_bar_x(0.75f, 420), 210, 1e-3) &&
          NEAR(calc_alpha_bar_x(0.1f, 420), 420, 1e-4), "alpha bar");
}

// ------------------------------------------------------------------------------------------------------------
static void test_drift(void)
{
    uint16_t p[8] = {200, 200, 200, 200, 200, 200, 200, 200};
    uint16_t hr[8] = {130, 130, 130, 130, 135, 135, 135, 135};
    float d;
    CHECK(calc_drift(p, hr, 8, &d) && NEAR(d, (1 - 130.0 / 135.0) * 100, 1e-3), "drift %f", d);
    CHECK(!calc_drift(p, hr, 3, &d), "too few samples");
    float w;
    CHECK(calc_mean_wpb(p, hr, 8, &w) && NEAR(w, 1600.0 / 1060.0, 1e-4), "mean W/bpm %f", w);
}

// ------------------------------------------------------------------------------------------------------------
static rr_proc_t s_rr;
static float s_win[RR_RING];

static void test_rr(void)
{
    float art;
    rr_reset(&s_rr);
    for (int i = 0; i < 20; i++) rr_add(&s_rr, 1000);
    int n = rr_window(&s_rr, s_win, &art);
    CHECK(n == 20 && art == 0, "clean: n %d art %f", n, art);

    rr_add(&s_rr, 2000);                                        // Missed beat
    n = rr_window(&s_rr, s_win, &art);
    CHECK(n == 22 && s_win[20] == 1000 && s_win[21] == 1000, "missed beat split: n %d %f %f", n, s_win[20], s_win[21]);

    rr_add(&s_rr, 400); rr_add(&s_rr, 620);                     // Extra beat
    n = rr_window(&s_rr, s_win, &art);
    CHECK(n == 23 && s_win[22] == 1020, "extra beat merged: n %d last %f", n, s_win[22]);

    rr_add(&s_rr, 1500);                                        // Other artifact
    n = rr_window(&s_rr, s_win, &art);
    CHECK(n == 24 && s_win[23] == 1000, "artifact replaced: %f", s_win[23]);
    CHECK(NEAR(art, 100.0 * 4 / 24, 1e-3), "artifacts %f %%", art);

    // Input checks: frames every 500 ms at 120 bpm (RR 500 ms), applied 5 s later
    rr_reset(&s_rr);
    uint32_t t = 0;
    for (int i = 0; i < 40; i++, t += 500) rr_input(&s_rr, t, 500, 120);
    n = rr_window(&s_rr, s_win, &art);
    CHECK(n == 30 && art == 0, "input delayed 5 s: n %d (30) art %f", n, art);
    // A run of doubled intervals with the heart rate of the frame still at 120: deleted, not in the series
    for (int i = 0; i < 6; i++, t += 500) rr_input(&s_rr, t, 1000, 120);
    for (int i = 0; i < 20; i++, t += 500) rr_input(&s_rr, t, 500, 120);
    n = rr_window(&s_rr, s_win, &art);
    float mx = 0;
    for (int i = 0; i < n; i++) mx = s_win[i] > mx ? s_win[i] : mx;
    CHECK(n == 50 && mx == 500 && NEAR(art, 100.0 * 6 / 56, 1e-3), "doubled run deleted: n %d max %f art %f", n, mx, art);
    // Frame without RR: the intervals of the 5 s before and after are deleted
    rr_reset(&s_rr);
    t = 0;
    for (int i = 0; i < 40; i++, t += 500) rr_input(&s_rr, t, 500, 120);
    rr_input(&s_rr, t - 250, 0, 120);                           // Between the last two frames
    for (int i = 0; i < 40; i++, t += 500) rr_input(&s_rr, t, 500, 120);
    n = rr_window(&s_rr, s_win, &art);
    // Deleted: received at t >= 19750 - 5000 (frames 30..39: 10) and before 19750 + 5000 (frames 40..49: 10)
    CHECK(n == 50 && NEAR(art, 100.0 * 20 / 70, 1e-3), "gap: n %d (50) art %f", n, art);

    // Window: 2 minutes
    rr_reset(&s_rr);
    for (int i = 0; i < 400; i++) rr_add(&s_rr, 500);
    n = rr_window(&s_rr, s_win, &art);
    CHECK(n == 240, "2 min at 120 bpm: %d", n);
}

// ------------------------------------------------------------------------------------------------------------
#define DFA_N 4096
static float s_x[DFA_N], s_scratch[DFA_N];

static float dfa(int n)
{
    float a = NAN;
    CHECK(calc_dfa_alpha1(s_x, n, s_scratch, &a), "dfa computed");
    return a;
}

static void test_dfa(void)
{
    float a;
    // White noise: α1 ≈ 0.5
    for (int i = 0; i < DFA_N; i++) s_x[i] = (float)(800 + 30 * gauss());
    a = dfa(DFA_N);
    CHECK(NEAR(a, 0.5, 0.1), "white noise α1 %f", a);
    printf("  white noise      α1 = %.3f\n", a);

    // Random walk (integrated white noise): α1 ≈ 1.5
    double acc = 0;
    for (int i = 0; i < DFA_N; i++) { acc += gauss(); s_x[i] = (float)(800 + acc); }
    a = dfa(DFA_N);
    CHECK(NEAR(a, 1.5, 0.12), "random walk α1 %f", a);
    printf("  random walk      α1 = %.3f\n", a);

    // 1/f noise (spectral synthesis, amplitude 1/sqrt(f), random phases): α1 ≈ 1.0
    static double re[DFA_N];
    memset(re, 0, sizeof(re));
    for (int k = 1; k < DFA_N / 2; k++) {
        const double amp = 1.0 / sqrt((double)k), ph = 2 * M_PI * uniform();
        for (int i = 0; i < DFA_N; i++) re[i] += amp * cos(2 * M_PI * k * i / DFA_N + ph);
    }
    for (int i = 0; i < DFA_N; i++) s_x[i] = (float)(800 + 20 * re[i]);
    a = dfa(DFA_N);
    CHECK(NEAR(a, 1.0, 0.15), "1/f noise α1 %f", a);
    printf("  1/f noise        α1 = %.3f\n", a);

    // Real window size (2 min, ~250 beats) of white noise: still about 0.5
    for (int i = 0; i < 250; i++) s_x[i] = (float)(800 + 30 * gauss());
    a = dfa(250);
    CHECK(NEAR(a, 0.5, 0.2), "250 beats of white noise α1 %f", a);

    CHECK(!calc_dfa_alpha1(s_x, DFA_MIN_BEATS - 1, s_scratch, &a), "too few beats");
}

// ------------------------------------------------------------------------------------------------------------
static void test_intervals(void)
{
    const iv_settings_t s = {600, 240, 240, 2, 150, 160};
    iv_t iv;
    iv_stop(&iv);
    iv_tick(&iv, &s, 1, true, 155);
    CHECK(iv.state == IV_IDLE && iv.total == 0, "idle does not run");

    iv_start(&iv);
    for (int i = 0; i < 600; i++) iv_tick(&iv, &s, 1, true, 120);
    CHECK(iv.state == IV_UP, "easy → up: %d", iv.state);
    iv_tick(&iv, &s, 1, true, 140);
    CHECK(iv.state == IV_UP, "still up below the band");
    iv_tick(&iv, &s, 1, true, 152);
    CHECK(iv.state == IV_ZONE && iv.t_zone == 0, "up → zone");
    for (int i = 0; i < 100; i++) iv_tick(&iv, &s, 1, true, 155);
    for (int i = 0; i < 50; i++) iv_tick(&iv, &s, 1, true, 165);     // Too high: does not count
    for (int i = 0; i < 50; i++) iv_tick(&iv, &s, 1, false, 0);      // No heart rate: does not count
    CHECK(iv.state == IV_ZONE && NEAR(iv.t_zone, 100, 1e-3), "t_zone only in the band: %f", iv.t_zone);
    for (int i = 0; i < 140; i++) iv_tick(&iv, &s, 1, true, 158);
    CHECK(iv.state == IV_REST, "zone → rest");
    for (int i = 0; i < 240; i++) iv_tick(&iv, &s, 1, true, 120);
    CHECK(iv.state == IV_UP && iv.cycle == 2, "rest → up, cycle 2");
    iv_tick(&iv, &s, 1, true, 155);
    for (int i = 0; i < 240; i++) iv_tick(&iv, &s, 1, true, 155);
    for (int i = 0; i < 240; i++) iv_tick(&iv, &s, 1, true, 120);
    CHECK(iv.state == IV_DONE && iv.cycle == 2, "done after 2 cycles: %d %d", iv.state, iv.cycle);
}

// ------------------------------------------------------------------------------------------------------------
// Example of § 6.9: stages 1, 2 out of range, 3 excluded (artifacts), 4 to 7 used: LT1 147 bpm 218 W, LT2 160 bpm 251 W
static void test_lt1(void)
{
    const lt1_settings_t s = {150, 15, 240, 1.0f, 0.5f};
    lt1_t t;
    lt1_start(&t);
    CHECK(NEAR(lt1_target_w(&t, &s), 120, 1e-3), "warm target start");
    for (int i = 0; i < 300; i++) lt1_tick(&t, &s, 1);
    CHECK(NEAR(lt1_target_w(&t, &s), 135, 1e-3), "warm target middle");
    for (int i = 0; i < 300; i++) lt1_tick(&t, &s, 1);
    CHECK(t.state == LT1_STAGE && t.stage == 1 && NEAR(lt1_target_w(&t, &s), 150, 1e-3), "stage 1");

    // α1 vs HR: 0.75 at 147, 0.5 at 160; α1 vs P: 0.75 at 218, 0.5 at 251
    const float mh = -0.25f / 13, mp = -0.25f / 33;
    for (int k = 1; k <= 7; k++) {
        const float p = 150 + 15 * (k - 1);
        float a = 0.75f + mp * (p - 218);
        const float hr = 147 + (a - 0.75f) / mh;
        if (k <= 2) a = 1.2f - 0.1f * (k - 1);                    // Out of range (α1 > 1.0)
        const float art = k == 3 ? 6.0f : 1.0f;                   // Excluded (α1 not reliable: > 5 %)
        for (int sec = 0; sec < 240; sec++) {
            if (sec % 5 == 0) CHECK(!lt1_sample(&t, &s, a, hr, p, art), "no stop");
            lt1_tick(&t, &s, 1);
        }
    }
    CHECK(t.stage_count == 7 && t.stage == 8, "7 stages: %d", t.stage_count);
    CHECK(t.stages[0].number == 1 && NEAR(t.stages[3].p, 195, 1e-3), "stage averages");

    // Stop during stage 8 after 30 s: not kept (fewer than 12 samples)
    for (int sec = 0; sec < 30; sec++) lt1_tick(&t, &s, 1);
    lt1_stop(&t);
    CHECK(t.state == LT1_DONE && t.stage_count == 7, "stage 8 not kept");

    lt1_result_t r;
    lt1_compute(t.stages, t.stage_count, s.alpha_hi, s.alpha_lo, &r);
    CHECK(t.stages[0].status == STAGE_OUT_OF_RANGE && t.stages[1].status == STAGE_OUT_OF_RANGE, "1, 2 out of range");
    CHECK(t.stages[2].status == STAGE_EXCLUDED && t.stages[3].status == STAGE_USED, "3 excluded, 4 used");
    CHECK(r.valid && r.hr_lt1 == 147 && r.p_lt1 == 218 && r.hr_lt2 == 160 && r.p_lt2 == 251,
          "LT1 %d bpm %d W, LT2 %d bpm %d W", r.hr_lt1, r.p_lt1, r.hr_lt2, r.p_lt2);

    // Fewer than 2 stages in range: no result
    lt1_compute(t.stages, 4, s.alpha_hi, s.alpha_lo, &r);
    CHECK(!r.valid, "one stage only: no result");

    // Stop by α1 below the low bound for 30 s
    lt1_start(&t);
    for (int i = 0; i < 600; i++) lt1_tick(&t, &s, 1);
    int stops = 0;
    for (int i = 0; i < 6; i++) stops += lt1_sample(&t, &s, 0.4f, 150, 150, 1);
    CHECK(stops == 1, "stop after 6 low α1");
    lt1_start(&t);
    for (int i = 0; i < 600; i++) lt1_tick(&t, &s, 1);
    for (int i = 0; i < 5; i++) lt1_sample(&t, &s, 0.4f, 150, 150, 1);
    CHECK(!lt1_sample(&t, &s, 0.6f, 150, 150, 1) && t.low_count == 0, "counter reset");

    // Stop after 70 s of measure in a stage (14 samples): stage kept
    lt1_start(&t);
    for (int i = 0; i < 600; i++) lt1_tick(&t, &s, 1);
    for (int sec = 0; sec < 130; sec++) { if (sec % 5 == 0) lt1_sample(&t, &s, 0.8f, 150, 150, 1); lt1_tick(&t, &s, 1); }
    lt1_stop(&t);
    CHECK(t.stage_count == 1 && t.stages[0].number == 1, "stage kept at stop: %d", t.stage_count);
}

// ------------------------------------------------------------------------------------------------------------
static void test_alerts(void)
{
    band_alert_t a;
    band_alert_reset(&a, BAND_UNKNOWN);
    int reached = 0, above = 0, below = 0;
    // 10 s in the range: one "reached" after 2 s
    for (int i = 0; i < 100; i++) reached += band_alert_update(&a, BAND_IN, 0.1f, 2, 30) == ALERT_REACHED;
    CHECK(reached == 1, "reached once: %d", reached);
    // A short spike above (1 s): nothing
    for (int i = 0; i < 10; i++) above += band_alert_update(&a, BAND_ABOVE, 0.1f, 2, 30) == ALERT_ABOVE;
    for (int i = 0; i < 10; i++) band_alert_update(&a, BAND_IN, 0.1f, 2, 30);
    CHECK(above == 0, "short spike ignored");
    // 65 s above: at 2 s, then repeated at 32 s and 62 s
    for (int i = 0; i < 650; i++) above += band_alert_update(&a, BAND_ABOVE, 0.1f, 2, 30) == ALERT_ABOVE;
    CHECK(above == 3, "above 3 times: %d", above);
    // No value: nothing, the state stays
    for (int i = 0; i < 50; i++) CHECK(band_alert_update(&a, BAND_UNKNOWN, 0.1f, 2, 30) != ALERT_REACHED, "unknown");
    // Back in the range, then below
    reached = 0;
    for (int i = 0; i < 30; i++) reached += band_alert_update(&a, BAND_IN, 0.1f, 2, 30) == ALERT_REACHED;
    for (int i = 0; i < 30; i++) below += band_alert_update(&a, BAND_BELOW, 0.1f, 2, 30) == ALERT_BELOW;
    CHECK(reached == 1 && below == 1, "reached %d below %d", reached, below);
    CHECK(band_pos(155, 150, 160) == BAND_IN && band_pos(161, 150, 160) == BAND_ABOVE && band_pos(149, 150, 160) == BAND_BELOW,
          "band_pos");
}

// ------------------------------------------------------------------------------------------------------------
static void test_vo2(void)
{
    vo2_settings_t s;
    vo2_defaults(&s);
    CHECK(s.warm_s == 600 && s.effort_s == 240 && s.rest_s == 180 && s.cool_s == 300 && s.p_effort == 260 &&
          s.p_rest == 120 && s.cycles == 4 && s.hr_max == 183 && s.surges, "defaults");
    CHECK(VO2_PRESET[4].cycles == 8 && VO2_PRESET[4].effort_s == 120 && VO2_PRESET[3].effort_s == 300, "presets");

    // Whole session, 0.1 s ticks. Power: the target (effort 260 − 10 W per effort); heart rate in an effort
    // 150 → 180 bpm (≥ 165 = 90 % of 183 for the second half), 125 bpm in the recovery
    static vo2_t v;
    vo2_start(&v);
    int ev_count[8] = {0}, max_count = 0;
    float target_300 = -1, target_365 = -1;
    vo2_state_t seq[16]; int nseq = 0; vo2_state_t last = VO2_IDLE;
    for (int i = 0; i < 40000 && v.state != VO2_DONE; i++) {
        if (v.state != last && nseq < 16) { seq[nseq++] = v.state; last = v.state; }
        const int cd = vo2_countdown(&v, &s);
        if (cd > max_count) max_count = cd;
        if (v.state == VO2_WARM && target_300 < 0 && v.t >= 300) target_300 = vo2_target_w(&v, &s);
        if (v.state == VO2_WARM && target_365 < 0 && v.t >= 365) target_365 = vo2_target_w(&v, &s);
        float p = vo2_target_w(&v, &s);
        if (v.state == VO2_EFFORT) p -= 10.0f * (v.cycle - 1);
        const int hr = v.state == VO2_EFFORT ? 150 + (int)(30 * v.t / s.effort_s) : 125;
        ev_count[vo2_tick(&v, &s, 0.1f, true, p, true, hr, true, v.state == VO2_EFFORT ? 92 - v.cycle : 80)]++;
    }
    // Warm-up, 4 × (effort, recovery), cool-down; then done (the loop stops there)
    CHECK(v.state == VO2_DONE && nseq == 10, "sequence: %d phases", nseq);
    CHECK(seq[0] == VO2_WARM && seq[1] == VO2_EFFORT && seq[2] == VO2_REST && seq[7] == VO2_EFFORT &&
          seq[8] == VO2_REST && seq[9] == VO2_COOL, "order");
    CHECK(ev_count[VO2_EV_GO] == 4 && ev_count[VO2_EV_DONE] == 1 && ev_count[VO2_EV_PHASE] == 5,
          "go %d done %d phase %d", ev_count[VO2_EV_GO], ev_count[VO2_EV_DONE], ev_count[VO2_EV_PHASE]);
    CHECK(ev_count[VO2_EV_COUNT] == 12, "countdown beeps 3 × 4: %d", ev_count[VO2_EV_COUNT]);
    CHECK(ev_count[VO2_EV_SURGE] == 2 && ev_count[VO2_EV_SURGE_END] == 2, "surges");
    CHECK(max_count == VO2_COUNTDOWN_S, "countdown from 10: %d", max_count);
    CHECK(target_300 == 120 && target_365 == 260, "warm-up target %f, surge %f", target_300, target_365);
    CHECK(v.effort_count == 4, "4 efforts");
    const vo2_effort_t *e = &v.efforts[0];
    float pe, he;
    CHECK(NEAR(e->time_s, 240, 0.2) && vo2_effort_power(e, &pe) && NEAR(pe, 260, 0.5), "effort 1: %f s %f W", e->time_s, pe);
    CHECK(NEAR(e->t_hr90, 120, 1.0), "time ≥ 165 bpm: %f", e->t_hr90);
    CHECK(e->hr_peak == 179 && vo2_effort_hr(e, &he) && NEAR(he, 164.5, 0.6), "HR peak %d mean %f", e->hr_peak, he);
    CHECK(e->hr_after == 125 && v.efforts[3].hr_after == 125, "HR 60 s after: %d %d", e->hr_after, v.efforts[3].hr_after);
    float rpm;
    CHECK(vo2_effort_cadence(e, &rpm) && NEAR(rpm, 91, 0.01) && vo2_effort_cadence(&v.efforts[3], &rpm) && NEAR(rpm, 88, 0.01),
          "cadence of the efforts: %f", rpm);
    CHECK(NEAR(e->p_last, 260, 0.5) && NEAR(v.efforts[3].p_last, 230, 0.5), "last minute %f %f", e->p_last,
          v.efforts[3].p_last);
    vo2_totals_t t;
    vo2_totals(&v, &t);
    CHECK(NEAR(t.t_hr90, 480, 4) && NEAR(t.p_mean, 245, 0.5), "totals %f s, %f W", t.t_hr90, t.p_mean);
    CHECK(t.drop_valid && NEAR(t.drop_pct, -30.0 / 260 * 100, 0.2), "drop %f %%", t.drop_pct);

    // Live power: 3 s average
    vo2_start(&v);
    for (int i = 0; i < 50; i++) vo2_tick(&v, &s, 0.1f, true, 200, false, 0, false, 0);
    for (int i = 0; i < 15; i++) vo2_tick(&v, &s, 0.1f, true, 300, false, 0, false, 0);
    float p3;
    CHECK(vo2_power(&v, &p3) && NEAR(p3, 250, 4), "3 s average %f", p3);
    CHECK(vo2_power_band(270, 260) == BAND_IN && vo2_power_band(280, 260) == BAND_ABOVE &&
          vo2_power_band(240, 260) == BAND_BELOW, "power band ±5 %%");
    for (int i = 0; i < 40; i++) vo2_tick(&v, &s, 0.1f, false, 0, false, 0, false, 0);
    CHECK(!vo2_power(&v, &p3), "no power for 4 s: no value");

    // Pause, skip, stop
    vo2_start(&v);
    vo2_tick(&v, &s, 1, true, 120, true, 100, false, 0);
    vo2_pause(&v, true);
    for (int i = 0; i < 100; i++) vo2_tick(&v, &s, 1, true, 120, true, 100, false, 0);
    CHECK(NEAR(v.t, 1, 1e-4) && v.state == VO2_WARM, "paused: t %f", v.t);
    CHECK(vo2_skip(&v, &s) == VO2_EV_GO && v.state == VO2_EFFORT && v.cycle == 1 && !v.paused, "skip the warm-up");
    for (int i = 0; i < 30; i++) vo2_tick(&v, &s, 1, true, 250, true, 170, false, 0);
    CHECK(vo2_skip(&v, &s) == VO2_EV_PHASE && v.state == VO2_REST && NEAR(v.efforts[0].time_s, 30, 1e-3),
          "skip the effort: 30 s kept");
    CHECK(vo2_countdown(&v, &s) == 0, "no countdown at the start of the recovery");
    CHECK(NEAR(v.efforts[0].p_last, 250, 0.5), "last minute of a 30 s effort: the whole effort");
    vo2_stop(&v);
    CHECK(v.state == VO2_DONE && v.effort_count == 1, "stop: statistics kept");

    // Last minute of the effort: 3:00 at 250 W then 1:00 at 230 W
    vo2_start(&v);
    vo2_skip(&v, &s);
    for (int i = 0; i < 1800; i++) vo2_tick(&v, &s, 0.1f, true, 250, false, 0, true, 90);
    for (int i = 0; i < 600; i++) vo2_tick(&v, &s, 0.1f, true, 230, false, 0, true, 90);
    float pm;
    CHECK(v.state == VO2_REST && vo2_effort_power(&v.efforts[0], &pm) && NEAR(pm, 245, 0.5) &&
          NEAR(v.efforts[0].p_last, 230, 0.5), "effort %f W, last minute %f W", pm, v.efforts[0].p_last);

    // Colour of the power: 10 s average, emptied at each phase change
    float pc;
    for (int i = 0; i < 1795; i++) vo2_tick(&v, &s, 0.1f, true, 120, false, 0, false, 0);   // Recovery at 120 W
    CHECK(v.state == VO2_REST && vo2_power_color(&v, &pc) && NEAR(pc, 120, 0.5), "colour in the recovery %f", pc);
    for (int i = 0; i < 10; i++) vo2_tick(&v, &s, 0.1f, true, 260, false, 0, false, 0);     // Effort 2 starts
    CHECK(v.state == VO2_EFFORT && vo2_power_color(&v, &pc) && NEAR(pc, 260, 0.5), "colour: only the new phase %f", pc);
    for (int i = 0; i < 200; i++) vo2_tick(&v, &s, 0.1f, true, (i / 5) % 2 ? 275 : 245, false, 0, false, 0);
    CHECK(vo2_power_color(&v, &pc) && vo2_power_band(pc, 260) == BAND_IN, "pedal strokes ±15 W: in the band %f", pc);
    for (int i = 0; i < 100; i++) vo2_tick(&v, &s, 0.1f, true, 230, false, 0, false, 0);
    CHECK(vo2_power_color(&v, &pc) && NEAR(pc, 230, 0.5), "10 s window %f", pc);

    // Warm-up of 6:00: no surge (it would end after the countdown)
    s.warm_s = 360;
    vo2_start(&v);
    v.t = 365;
    CHECK(!vo2_surge(&v, &s), "no surge in a short warm-up");
}

int main(void)
{
    test_gauge();
    test_drift();
    test_rr();
    test_dfa();
    test_intervals();
    test_lt1();
    test_alerts();
    test_vo2();
    if (failures) printf("%d failure(s)\n", failures);
    else printf("All UI calculation tests passed\n");
    return failures ? 1 : 0;
}
