// Calculations of the user interface (see ui_calc.h). Pure C: no LVGL, no ESP-IDF.
#include "ui_calc.h"
#include <math.h>
#include <string.h>

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// =============================================================================================================
// Segmented gauge (§ 6.1)
// =============================================================================================================

float calc_seg_start(int i) { return 135.0f + 54.0f * i + 2.0f; }

int calc_gauge_segment(const int B[6], float v)
{
    int i = 0;
    while (i < GAUGE_SEGMENTS - 1 && v >= B[i + 1]) i++;
    return i;
}

float calc_gauge_angle(const int B[6], float v)
{
    const int i = calc_gauge_segment(B, v);
    const float span = (float)(B[i + 1] - B[i]);
    const float f = span > 0 ? clampf((v - B[i]) / span, 0, 1) : 0;
    return calc_seg_start(i) + 50.0f * f;
}

// =============================================================================================================
// Heart rate zones (§ 6.2, 6.3, 6.10)
// =============================================================================================================

void calc_hr_bounds(const int Z[HR_ZONES], int B[6])
{
    for (int i = 0; i < HR_ZONES; i++) B[i] = Z[i];
    B[5] = Z[4] + 25 > 200 ? Z[4] + 25 : 200;
}

int calc_hr_zone(const int Z[HR_ZONES], int hr)
{
    int zone = 1;
    for (int k = 1; k <= HR_ZONES; k++) {
        if (hr >= Z[k - 1]) zone = k;
    }
    return zone;
}

bool calc_zone_edit(int Z[HR_ZONES], int k, int delta)
{
    if (k < 0 || k >= HR_ZONES) return false;
    const int v = Z[k] + delta;
    const int lo = k == 0 ? 40 : Z[k - 1] + 2;
    const int hi = k == HR_ZONES - 1 ? 220 : Z[k + 1] - 2;
    if (v < lo || v > hi) return false;
    Z[k] = v;
    return true;
}

int calc_apply_lt1(const int Z[HR_ZONES], int hr_lt1)
{
    return clampi(hr_lt1, Z[1] + 2, Z[3] - 2);
}

// =============================================================================================================
// Zone 2 session (§ 6.4)
// =============================================================================================================

static bool efficiency(const uint16_t *p, const uint16_t *hr, int from, int to, double *ef)
{
    double sp = 0, sh = 0;
    for (int j = from; j < to; j++) { sp += p[j]; sh += hr[j]; }
    if (sh <= 0) return false;
    *ef = sp / sh;
    return true;
}

bool calc_drift(const uint16_t *p, const uint16_t *hr, int n, float *drift_pct)
{
    const int half = n / 2;
    if (half < 2) return false;
    double ef1, ef2;
    if (!efficiency(p, hr, 0, half, &ef1) || !efficiency(p, hr, half, n, &ef2) || ef1 <= 0) return false;
    *drift_pct = (float)((ef1 - ef2) / ef1 * 100.0);
    return true;
}

bool calc_mean_wpb(const uint16_t *p, const uint16_t *hr, int n, float *wpb)
{
    double ef;
    if (n < 1 || !efficiency(p, hr, 0, n, &ef)) return false;
    *wpb = (float)ef;
    return true;
}

// =============================================================================================================
// α1 bar (§ 6.5)
// =============================================================================================================

float calc_alpha_bar_x(float a, float width)
{
    if (a > 1.2f) a = 1.2f;
    return clampf(width * (1.2f - a) / 0.9f, 0, width);
}

// =============================================================================================================
// RR correction (§ 6.6)
// =============================================================================================================

void rr_reset(rr_proc_t *p) { memset(p, 0, sizeof(*p)); }

static void rr_push(rr_proc_t *p, float rr, bool corrected)
{
    const uint32_t i = p->count % RR_RING;
    p->rr[i] = (uint16_t)clampf(rr + 0.5f, 1, 65535);
    p->corrected[i] = corrected;
    p->count++;
}

// Median of the last RR_MEDIAN_N corrected intervals (fewer at the start)
static float rr_median(const rr_proc_t *p)
{
    uint16_t v[RR_MEDIAN_N];
    const int n = p->count < RR_MEDIAN_N ? (int)p->count : RR_MEDIAN_N;
    for (int k = 0; k < n; k++) v[k] = p->rr[(p->count - 1 - k) % RR_RING];
    for (int a = 1; a < n; a++) {                     // Insertion sort (11 values)
        const uint16_t x = v[a];
        int b = a - 1;
        while (b >= 0 && v[b] > x) { v[b + 1] = v[b]; b--; }
        v[b + 1] = x;
    }
    return (n % 2) ? v[n / 2] : 0.5f * (v[n / 2 - 1] + v[n / 2]);
}

void rr_add(rr_proc_t *p, uint16_t raw)
{
    if (raw == 0) return;
    // Not enough history for a median: taken as it is
    if (p->count < 3) { rr_push(p, raw, false); return; }
    const float m = rr_median(p);

    // A short interval is waiting: with this one, an extra beat if their sum is within ±20 % of the median
    if (p->pending) {
        const float sum = (float)p->pending + raw;
        p->pending = 0;
        if (fabsf(sum - m) <= 0.2f * m) { rr_push(p, sum, true); return; }
        rr_push(p, m, true);                          // Alone: an artifact, replaced by the median
    }

    const float ratio = raw / m;
    if (fabsf(raw - m) <= 0.2f * m) {
        rr_push(p, raw, false);
    } else if (ratio >= 1.8f && ratio <= 2.2f) {      // Missed beat: two halves
        rr_push(p, raw / 2.0f, true);
        rr_push(p, raw / 2.0f, true);
    } else if (raw < m) {                             // Short: maybe the first half of an extra beat
        p->pending = raw;
    } else {                                          // Other artifact: the median (real time, no next neighbour)
        rr_push(p, m, true);
    }
}

int rr_window(const rr_proc_t *p, float *out, float *artifacts_pct)
{
    const int avail = p->count < RR_RING ? (int)p->count : RR_RING;
    int n = 0, corrected = 0;
    uint32_t total_ms = 0;
    while (n < avail && total_ms < RR_WINDOW_MS) {
        const uint32_t i = (p->count - 1 - n) % RR_RING;
        total_ms += p->rr[i];
        corrected += p->corrected[i];
        n++;
    }
    for (int k = 0; k < n; k++) out[k] = p->rr[(p->count - n + k) % RR_RING];   // Oldest first
    if (artifacts_pct) *artifacts_pct = n ? 100.0f * corrected / n : 0;
    return n;
}

// =============================================================================================================
// DFA α1 (§ 6.7)
// =============================================================================================================

bool calc_linfit(const float *x, const float *y, int n, float *m, float *b)
{
    if (n < 2) return false;
    double mx = 0, my = 0;
    for (int i = 0; i < n; i++) { mx += x[i]; my += y[i]; }
    mx /= n; my /= n;
    double sxy = 0, sxx = 0;
    for (int i = 0; i < n; i++) { sxy += (x[i] - mx) * (y[i] - my); sxx += (x[i] - mx) * (x[i] - mx); }
    if (sxx <= 0) return false;
    *m = (float)(sxy / sxx);
    *b = (float)(my - sxy / sxx * mx);
    return true;
}

bool calc_dfa_alpha1(const float *rr, int N, float *y, float *alpha1)
{
    if (N < DFA_MIN_BEATS) return false;
    double mean = 0;
    for (int k = 0; k < N; k++) mean += rr[k];
    mean /= N;
    double acc = 0;
    for (int k = 0; k < N; k++) { acc += rr[k] - mean; y[k] = (float)acc; }

    float u[13], v[13];
    int points = 0;
    for (int n = 4; n <= 16; n++) {
        const int M = N / n;
        // x = 0..n-1 in each box
        const double sx = n * (n - 1) / 2.0, sxx = (n - 1) * n * (2.0 * n - 1) / 6.0;
        const double den = n * sxx - sx * sx;
        double sum = 0;
        for (int j = 0; j < M; j++) {
            const float *box = y + j * n;
            double sy = 0, sxy = 0;
            for (int k = 0; k < n; k++) { sy += box[k]; sxy += k * (double)box[k]; }
            const double a = (n * sxy - sx * sy) / den;
            const double b = (sy - a * sx) / n;
            for (int k = 0; k < n; k++) { const double r = box[k] - (a * k + b); sum += r * r; }
        }
        const double F = sqrt(sum / ((double)M * n));
        if (F <= 0) return false;
        u[points] = (float)log10((double)n);
        v[points] = (float)log10(F);
        points++;
    }
    float m, b;
    if (!calc_linfit(u, v, points, &m, &b)) return false;
    *alpha1 = m;
    return true;
}

// =============================================================================================================
// Intervals at threshold (§ 6.11)
// =============================================================================================================

bool iv_in_band(const iv_settings_t *s, bool hr_valid, int hr)
{
    return hr_valid && hr >= s->hr_lo && hr <= s->hr_hi;
}

void iv_start(iv_t *iv)
{
    memset(iv, 0, sizeof(*iv));
    iv->state = IV_EASY;
    iv->cycle = 1;
}

void iv_stop(iv_t *iv)
{
    memset(iv, 0, sizeof(*iv));
    iv->state = IV_IDLE;
    iv->cycle = 1;
}

void iv_tick(iv_t *iv, const iv_settings_t *s, float dt, bool hr_valid, int hr)
{
    if (iv->state == IV_IDLE || iv->state == IV_DONE) return;
    const bool in_band = iv_in_band(s, hr_valid, hr);
    iv->total += dt;
    iv->t += dt;
    switch (iv->state) {
        case IV_EASY:
            if (iv->t >= s->warm_s) { iv->state = IV_UP; iv->t = 0; iv->t_zone = 0; }
            break;
        case IV_UP:
            if (in_band) { iv->state = IV_ZONE; iv->t = 0; }
            break;
        case IV_ZONE:
            if (in_band) iv->t_zone += dt;        // The time only counts in the band
            if (iv->t_zone >= s->high_s) { iv->state = IV_REST; iv->t = 0; }
            break;
        case IV_REST:
            if (iv->t >= s->rest_s) {
                iv->t = 0;
                iv->t_zone = 0;
                iv->cycle++;
                if (iv->cycle > s->cycles) { iv->state = IV_DONE; iv->cycle = s->cycles; }
                else iv->state = IV_UP;
            }
            break;
        default:
            break;
    }
}

// =============================================================================================================
// LT1 test (§ 6.8, 6.9)
// =============================================================================================================

static void lt1_reset_acc(lt1_t *t)
{
    t->n = 0;
    t->sum_alpha = t->sum_hr = t->sum_p = t->sum_art = 0;
}

static void lt1_close_stage(lt1_t *t)
{
    if (t->n > 0 && t->stage_count < LT1_MAX_STAGES) {
        lt1_stage_t *st = &t->stages[t->stage_count++];
        st->alpha = t->sum_alpha / t->n;
        st->hr = t->sum_hr / t->n;
        st->p = t->sum_p / t->n;
        st->art = t->sum_art / t->n;
        st->status = STAGE_USED;
        st->number = (uint8_t)t->stage;
    }
    lt1_reset_acc(t);
}

void lt1_start(lt1_t *t)
{
    memset(t, 0, sizeof(*t));
    t->state = LT1_WARM;
}

bool lt1_tick(lt1_t *t, const lt1_settings_t *s, float dt)
{
    if (t->state == LT1_WARM) {
        t->t += dt;
        if (t->t >= LT1_WARM_S) {
            t->state = LT1_STAGE;
            t->stage = 1;
            t->t = 0;
            lt1_reset_acc(t);
        }
    } else if (t->state == LT1_STAGE) {
        t->t += dt;
        if (t->t >= s->dur_s) {
            lt1_close_stage(t);
            t->stage++;
            t->t = 0;
            return true;
        }
    }
    return false;
}

bool lt1_sample(lt1_t *t, const lt1_settings_t *s, float alpha1, float hr, float p, float art)
{
    if (t->state != LT1_STAGE) return false;
    if (t->t >= LT1_SETTLE_S) {
        t->n++;
        t->sum_alpha += alpha1;
        t->sum_hr += hr;
        t->sum_p += p;
        t->sum_art += art;
    }
    t->low_count = alpha1 < s->alpha_lo ? t->low_count + 1 : 0;
    return t->low_count >= LT1_LOW_STOP;
}

void lt1_stop(lt1_t *t)
{
    if (t->state == LT1_STAGE && t->n >= LT1_MIN_SAMPLES) lt1_close_stage(t);
    lt1_reset_acc(t);
    t->state = LT1_DONE;
}

float lt1_target_w(const lt1_t *t, const lt1_settings_t *s)
{
    if (t->state == LT1_WARM) return 120.0f + 30.0f * clampf(t->t / LT1_WARM_S, 0, 1);
    if (t->state == LT1_STAGE) return (float)(s->first_w + (t->stage - 1) * s->inc_w);
    return 0;
}

float lt1_stage_art(const lt1_t *t)
{
    return t->n ? t->sum_art / t->n : 0;
}

void lt1_compute(lt1_stage_t *st, int n, float alpha_hi, float alpha_lo, lt1_result_t *r)
{
    float hr[LT1_MAX_STAGES], p[LT1_MAX_STAGES], a[LT1_MAX_STAGES];
    int used = 0;
    memset(r, 0, sizeof(*r));
    for (int i = 0; i < n; i++) {
        if (st[i].art > LT1_ART_MAX) st[i].status = STAGE_EXCLUDED;
        else if (st[i].alpha > alpha_hi + 1e-4f || st[i].alpha < alpha_lo - 1e-4f) st[i].status = STAGE_OUT_OF_RANGE;
        else {
            st[i].status = STAGE_USED;
            hr[used] = st[i].hr;
            p[used] = st[i].p;
            a[used] = st[i].alpha;
            used++;
        }
    }
    float mh, bh, mp, bp;
    if (used < 2 || !calc_linfit(hr, a, used, &mh, &bh) || !calc_linfit(p, a, used, &mp, &bp)) return;
    if (mh == 0 || mp == 0) return;
    const float v[4] = {(0.75f - bh) / mh, (0.75f - bp) / mp, (0.5f - bh) / mh, (0.5f - bp) / mp};
    for (int i = 0; i < 4; i++) {
        if (!isfinite(v[i]) || v[i] < 0 || v[i] > 2000) return;
    }
    r->hr_lt1 = (int)lroundf(v[0]);
    r->p_lt1 = (int)lroundf(v[1]);
    r->hr_lt2 = (int)lroundf(v[2]);
    r->p_lt2 = (int)lroundf(v[3]);
    r->valid = true;
}

// =============================================================================================================
// Target alerts
// =============================================================================================================

band_pos_t band_pos(float v, float lo, float hi)
{
    return v > hi ? BAND_ABOVE : v < lo ? BAND_BELOW : BAND_IN;
}

void band_alert_reset(band_alert_t *a, band_pos_t state)
{
    a->state = (int8_t)state;
    a->pending = (int8_t)state;
    a->held = 0;
    a->since = 0;
}

static alert_t alert_of(int8_t pos)
{
    return pos == BAND_IN ? ALERT_REACHED : pos == BAND_ABOVE ? ALERT_ABOVE : pos == BAND_BELOW ? ALERT_BELOW : ALERT_NONE;
}

alert_t band_alert_update(band_alert_t *a, band_pos_t pos, float dt, float hold_s, float repeat_s)
{
    if (pos != a->pending) {
        a->pending = (int8_t)pos;
        a->held = 0;
    } else {
        a->held += dt;
    }
    if (pos != BAND_UNKNOWN && a->pending != a->state && a->held >= hold_s) {
        a->state = a->pending;
        a->since = 0;
        return alert_of(a->state);
    }
    if (a->state == BAND_ABOVE || a->state == BAND_BELOW) {
        a->since += dt;
        if (a->since >= repeat_s) {
            a->since = 0;
            return alert_of(a->state);
        }
    }
    return ALERT_NONE;
}
