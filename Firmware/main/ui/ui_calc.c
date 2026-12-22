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

static void rr_push(rr_proc_t *p, float rr, uint8_t state)
{
    const uint32_t i = p->count % RR_RING;
    p->rr[i] = (uint16_t)clampf(rr + 0.5f, 1, 65535);
    p->corrected[i] = state;
    p->count++;
}

// Median of the last RR_MEDIAN_N intervals not deleted (fewer at the start); 0: none
static float rr_median(const rr_proc_t *p)
{
    uint16_t v[RR_MEDIAN_N];
    int n = 0;
    const uint32_t avail = p->count < RR_RING ? p->count : RR_RING;
    for (uint32_t k = 0; k < avail && n < RR_MEDIAN_N; k++) {
        const uint32_t i = (p->count - 1 - k) % RR_RING;
        if (p->corrected[i] != RR_DELETED) v[n++] = p->rr[i];
    }
    if (n == 0) return 0;
    for (int a = 1; a < n; a++) {                     // Insertion sort (11 values)
        const uint16_t x = v[a];
        int b = a - 1;
        while (b >= 0 && v[b] > x) { v[b + 1] = v[b]; b--; }
        v[b + 1] = x;
    }
    return (n % 2) ? v[n / 2] : 0.5f * (v[n / 2 - 1] + v[n / 2]);
}

static uint32_t rr_kept(const rr_proc_t *p)
{
    uint32_t n = 0;
    const uint32_t avail = p->count < RR_RING ? p->count : RR_RING;
    for (uint32_t k = 0; k < avail && n < 3; k++) n += p->corrected[(p->count - 1 - k) % RR_RING] != RR_DELETED;
    return n;
}

void rr_add_checked(rr_proc_t *p, uint16_t raw, bool bad)
{
    if (raw == 0) return;
    if (bad) {
        if (p->pending) {                             // The short interval waiting stays alone: an artifact
            const float m = rr_median(p);
            rr_push(p, m > 0 ? m : p->pending, RR_CORRECTED);
            p->pending = 0;
        }
        rr_push(p, raw, RR_DELETED);
        return;
    }
    // Not enough history for a median: taken as it is
    if (rr_kept(p) < 3) { rr_push(p, raw, RR_OK); return; }
    const float m = rr_median(p);

    // A short interval is waiting: with this one, an extra beat if their sum is within ±20 % of the median
    if (p->pending) {
        const float sum = (float)p->pending + raw;
        p->pending = 0;
        if (fabsf(sum - m) <= 0.2f * m) { rr_push(p, sum, RR_CORRECTED); return; }
        rr_push(p, m, RR_CORRECTED);                  // Alone: an artifact, replaced by the median
    }

    const float ratio = raw / m;
    if (fabsf(raw - m) <= 0.2f * m) {
        rr_push(p, raw, RR_OK);
    } else if (ratio >= 1.8f && ratio <= 2.2f) {      // Missed beat: two halves
        rr_push(p, raw / 2.0f, RR_CORRECTED);
        rr_push(p, raw / 2.0f, RR_CORRECTED);
    } else if (raw < m) {                             // Short: maybe the first half of an extra beat
        p->pending = raw;
    } else {                                          // Other artifact: the median (real time, no next neighbour)
        rr_push(p, m, RR_CORRECTED);
    }
}

void rr_add(rr_proc_t *p, uint16_t raw) { rr_add_checked(p, raw, false); }

static void rr_release(rr_proc_t *p)
{
    rr_add_checked(p, p->queue[0].rr, p->queue[0].bad);
    p->queue_n--;
    memmove(&p->queue[0], &p->queue[1], sizeof(p->queue[0]) * p->queue_n);
}

void rr_input(rr_proc_t *p, uint32_t t_ms, uint16_t rr_ms, uint8_t hr)
{
    if (rr_ms == 0) {
        // Frame without RR: the strap lost the signal. The intervals of the 5 s before and after are deleted.
        for (int k = 0; k < p->queue_n; k++) {
            if (t_ms - p->queue[k].t_ms <= RR_GAP_MS) p->queue[k].bad = 1;
        }
        p->gap_until_ms = t_ms + RR_GAP_MS;
        p->gap_seen = true;
    } else {
        rr_in_t in = {t_ms, rr_ms, hr, 0};
        if (p->gap_seen && (int32_t)(p->gap_until_ms - t_ms) > 0) in.bad = 1;
        if (hr > 0 && fabsf(rr_ms * hr / 60000.0f - 1.0f) > RR_HR_TOL) in.bad = 1;
        if (p->queue_n == RR_QUEUE) rr_release(p);
        p->queue[p->queue_n++] = in;
    }
    while (p->queue_n > 0 && t_ms - p->queue[0].t_ms >= RR_GAP_MS) rr_release(p);
}

int rr_window(const rr_proc_t *p, float *out, float *artifacts_pct)
{
    const int avail = p->count < RR_RING ? (int)p->count : RR_RING;
    int n = 0, corrected = 0, kept = 0;
    uint32_t total_ms = 0;
    while (n < avail && total_ms < RR_WINDOW_MS) {
        const uint32_t i = (p->count - 1 - n) % RR_RING;
        total_ms += p->rr[i];
        corrected += p->corrected[i] != RR_OK;
        kept += p->corrected[i] != RR_DELETED;
        n++;
    }
    int k = 0;
    for (int j = 0; j < n; j++) {                     // Oldest first, deleted ones left out
        const uint32_t i = (p->count - n + j) % RR_RING;
        if (p->corrected[i] != RR_DELETED) out[k++] = p->rr[i];
    }
    if (artifacts_pct) *artifacts_pct = n ? 100.0f * corrected / n : 0;
    return kept;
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
    t->n = t->n_all = 0;
    t->sum_alpha = t->sum_hr = t->sum_p = t->sum_art = 0;
}

static void lt1_close_stage(lt1_t *t)
{
    if (t->n_all > 0 && t->stage_count < LT1_MAX_STAGES) {
        lt1_stage_t *st = &t->stages[t->stage_count++];
        const int n = t->n > 0 ? t->n : 1;
        st->alpha = t->sum_alpha / n;
        st->hr = t->sum_hr / n;
        st->p = t->sum_p / n;
        st->art = t->sum_art / t->n_all;
        st->status = t->n >= LT1_MIN_RELIABLE ? STAGE_USED : STAGE_EXCLUDED;
        st->number = (uint8_t)t->stage;
        st->reliable = (uint8_t)(t->n < 255 ? t->n : 255);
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
    const bool reliable = art <= ALPHA_ART_MAX;
    if (t->t >= LT1_SETTLE_S) {
        t->n_all++;
        t->sum_art += art;
        if (reliable) {
            t->n++;
            t->sum_alpha += alpha1;
            t->sum_hr += hr;
            t->sum_p += p;
        }
    }
    if (reliable) t->low_count = alpha1 < s->alpha_lo ? t->low_count + 1 : 0;
    return t->low_count >= LT1_LOW_STOP;
}

void lt1_stop(lt1_t *t)
{
    if (t->state == LT1_STAGE && t->n_all >= LT1_MIN_SAMPLES) lt1_close_stage(t);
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
    return t->n_all ? t->sum_art / t->n_all : 0;
}

void lt1_compute(lt1_stage_t *st, int n, float alpha_hi, float alpha_lo, lt1_result_t *r)
{
    float hr[LT1_MAX_STAGES], p[LT1_MAX_STAGES], a[LT1_MAX_STAGES];
    int used = 0;
    memset(r, 0, sizeof(*r));
    for (int i = 0; i < n; i++) {
        if (st[i].reliable < LT1_MIN_RELIABLE) st[i].status = STAGE_EXCLUDED;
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

// =============================================================================================================
// VO₂max intervals (fixed time)
// =============================================================================================================

const vo2_preset_t VO2_PRESET[VO2_PRESETS] = {{4, 240, 180}, {5, 240, 180}, {6, 240, 180}, {5, 300, 180}, {8, 120, 120}};

#define VO2_SURGE_1_S  360
#define VO2_SURGE_2_S  480

static void vo2_win_init(vo2_win_t *w, int n, float bucket_s)
{
    memset(w, 0, sizeof(*w));
    w->n = n;
    w->bucket_s = bucket_s;
}
static void vo2_win_add(vo2_win_t *w, float dt, bool valid, float x)
{
    while (dt > 0) {
        const float step = fminf(dt, w->bucket_s - w->bucket_t);
        if (valid) {
            w->sum[w->head] += x * step;
            w->time[w->head] += step;
        }
        w->bucket_t += step;
        dt -= step;
        if (w->bucket_t >= w->bucket_s - 1e-6f) {
            w->head = (w->head + 1) % w->n;
            w->sum[w->head] = w->time[w->head] = 0;
            w->bucket_t = 0;
        }
    }
}
static bool vo2_win_mean(const vo2_win_t *w, float *x)
{
    float sum = 0, time = 0;
    for (int i = 0; i < w->n; i++) { sum += w->sum[i]; time += w->time[i]; }
    if (time < 0.05f) return false;
    *x = sum / time;
    return true;
}
static void vo2_win_clear(vo2_win_t *w) { vo2_win_init(w, w->n, w->bucket_s); }

void vo2_defaults(vo2_settings_t *s)
{
    memset(s, 0, sizeof(*s));
    s->warm_s = 600;
    s->effort_s = 240;
    s->rest_s = 180;
    s->cool_s = 300;
    s->p_effort = 260;
    s->p_rest = 120;
    s->cycles = 4;
    s->hr_max = 183;
    s->surges = 1;
}

void vo2_init(vo2_t *v)
{
    memset(v, 0, sizeof(*v));
    v->state = VO2_IDLE;
    v->since_effort = -1;
    vo2_win_init(&v->pw_show, 30, VO2_POWER_S / 30);
    vo2_win_init(&v->pw_color, 20, VO2_COLOR_S / 20);
    vo2_win_init(&v->pw_last, 60, VO2_LAST_S / 60);
}
void vo2_start(vo2_t *v)
{
    const vo2_win_t show = v->pw_show;   // The live power goes on
    vo2_init(v);
    if (show.n) v->pw_show = show;
    v->state = VO2_WARM;
}

float vo2_phase_s(const vo2_t *v, const vo2_settings_t *s)
{
    switch (v->state) {
        case VO2_WARM:   return s->warm_s;
        case VO2_EFFORT: return s->effort_s;
        case VO2_REST:   return s->rest_s;
        case VO2_COOL:   return s->cool_s;
        default:         return 0;
    }
}

float vo2_left_s(const vo2_t *v, const vo2_settings_t *s)
{
    const float left = vo2_phase_s(v, s) - v->t;
    return left > 0 ? left : 0;
}

// The phase that follows the current one ends in an effort
static bool vo2_effort_next(const vo2_t *v, const vo2_settings_t *s)
{
    return v->state == VO2_WARM || (v->state == VO2_REST && v->cycle < s->cycles);
}

int vo2_countdown(const vo2_t *v, const vo2_settings_t *s)
{
    if (!vo2_effort_next(v, s)) return 0;
    const float left = vo2_left_s(v, s);
    return left > 0 && left <= VO2_COUNTDOWN_S ? (int)ceilf(left) : 0;
}

static bool vo2_in_surge(const vo2_settings_t *s, float t)
{
    if (!s->surges) return false;
    const int starts[2] = {VO2_SURGE_1_S, VO2_SURGE_2_S};
    for (int i = 0; i < 2; i++) {
        // A surge only if it ends before the countdown of the first effort
        if (starts[i] + VO2_SURGE_S > s->warm_s - VO2_COUNTDOWN_S) continue;
        if (t >= starts[i] && t < starts[i] + VO2_SURGE_S) return true;
    }
    return false;
}

bool vo2_surge(const vo2_t *v, const vo2_settings_t *s)
{
    return v->state == VO2_WARM && vo2_in_surge(s, v->t);
}

float vo2_target_w(const vo2_t *v, const vo2_settings_t *s)
{
    switch (v->state) {
        case VO2_WARM:   return vo2_surge(v, s) ? s->p_effort : s->p_rest;
        case VO2_EFFORT: return s->p_effort;
        case VO2_REST:
        case VO2_COOL:   return s->p_rest;
        default:         return 0;
    }
}

// Next phase, t = 0. Returns its event.
static vo2_event_t vo2_next(vo2_t *v, const vo2_settings_t *s)
{
    v->t = 0;
    vo2_win_clear(&v->pw_color);         // The colour follows the new target at once
    switch (v->state) {
        case VO2_WARM:
        case VO2_REST:
            if (v->state == VO2_REST && v->cycle >= s->cycles) { v->state = VO2_COOL; return VO2_EV_PHASE; }
            v->state = VO2_EFFORT;
            v->cycle++;
            if (v->cycle > VO2_MAX_CYCLES) v->cycle = VO2_MAX_CYCLES;
            v->effort_count = v->cycle;
            memset(&v->efforts[v->cycle - 1], 0, sizeof(v->efforts[0]));
            vo2_win_clear(&v->pw_last);
            v->since_effort = -1;        // The previous recovery measure is over
            return VO2_EV_GO;
        case VO2_EFFORT:
            v->state = VO2_REST;
            v->since_effort = 0;
            return VO2_EV_PHASE;
        case VO2_COOL:
            v->state = VO2_DONE;
            v->paused = false;
            return VO2_EV_DONE;
        default:
            return VO2_EV_NONE;
    }
}


bool vo2_power(const vo2_t *v, float *p) { return v->pw_show.n && vo2_win_mean(&v->pw_show, p); }
bool vo2_power_color(const vo2_t *v, float *p) { return v->pw_color.n && vo2_win_mean(&v->pw_color, p); }

band_pos_t vo2_power_band(float p, float target)
{
    return band_pos(p, target * (1 - VO2_POWER_TOL), target * (1 + VO2_POWER_TOL));
}

vo2_event_t vo2_tick(vo2_t *v, const vo2_settings_t *s, float dt, bool p_valid, float p, bool hr_valid, int hr,
                     bool cad_valid, float cad)
{
    if (dt > 0) vo2_win_add(&v->pw_show, dt, p_valid, p);
    if (v->state == VO2_IDLE || v->state == VO2_DONE || v->paused || dt <= 0) return VO2_EV_NONE;
    vo2_win_add(&v->pw_color, dt, p_valid, p);
    vo2_event_t ev = VO2_EV_NONE;
    const float before = v->t;
    v->t += dt;

    // Measures of the effort
    if (v->state == VO2_EFFORT && v->cycle >= 1) {
        vo2_effort_t *e = &v->efforts[v->cycle - 1];
        e->time_s += dt;
        if (p_valid) { e->p_time += dt; e->p_sum += p * dt; }
        if (cad_valid) { e->c_time += dt; e->c_sum += cad * dt; }
        vo2_win_add(&v->pw_last, dt, p_valid, p);
        float last;
        if (e->time_s >= 1 && vo2_win_mean(&v->pw_last, &last)) e->p_last = last;
        if (hr_valid && hr > 0) {
            e->hr_time += dt;
            e->hr_sum += hr * dt;
            if (hr > e->hr_peak) e->hr_peak = (uint8_t)(hr < 255 ? hr : 255);
            if (hr * 10 >= 9 * s->hr_max) e->t_hr90 += dt;
        }
    }
    // Heart rate 60 s after the end of the last effort
    if (v->since_effort >= 0) {
        v->since_effort += dt;
        if (v->since_effort >= VO2_HR_RECOVERY_S) {
            if (hr_valid && hr > 0 && v->effort_count >= 1) v->efforts[v->effort_count - 1].hr_after = (uint8_t)hr;
            v->since_effort = -1;
        }
    }

    // Countdown beeps (3, 2, 1) and warm-up surges
    if (vo2_effort_next(v, s)) {
        const float len = vo2_phase_s(v, s);
        for (int k = 3; k >= 1; k--) {
            if (len - before > k && len - v->t <= k) ev = VO2_EV_COUNT;
        }
    }
    if (v->state == VO2_WARM) {
        const bool was = vo2_in_surge(s, before), is = vo2_in_surge(s, v->t);
        if (!was && is) ev = VO2_EV_SURGE;
        else if (was && !is) ev = VO2_EV_SURGE_END;
    }

    // End of the phase: the next one (several if dt is long; the time left over is carried)
    while (v->state != VO2_DONE && v->t >= vo2_phase_s(v, s)) {
        const float over = v->t - vo2_phase_s(v, s);
        ev = vo2_next(v, s);
        v->t = over;
    }
    return ev;
}

void vo2_pause(vo2_t *v, bool paused)
{
    if (v->state != VO2_IDLE && v->state != VO2_DONE) v->paused = paused;
}

vo2_event_t vo2_skip(vo2_t *v, const vo2_settings_t *s)
{
    if (v->state == VO2_IDLE || v->state == VO2_DONE) return VO2_EV_NONE;
    v->paused = false;
    return vo2_next(v, s);
}

void vo2_stop(vo2_t *v)
{
    v->state = VO2_DONE;
    v->paused = false;
}

bool vo2_effort_cadence(const vo2_effort_t *e, float *rpm)
{
    if (e->c_time < 1) return false;
    *rpm = e->c_sum / e->c_time;
    return true;
}
bool vo2_effort_power(const vo2_effort_t *e, float *p)
{
    if (e->p_time < 1) return false;
    *p = e->p_sum / e->p_time;
    return true;
}

bool vo2_effort_hr(const vo2_effort_t *e, float *hr)
{
    if (e->hr_time < 1) return false;
    *hr = e->hr_sum / e->hr_time;
    return true;
}

void vo2_totals(const vo2_t *v, vo2_totals_t *t)
{
    memset(t, 0, sizeof(*t));
    float p_sum = 0, p_time = 0, first = 0, last = 0;
    int with_power = 0;
    for (int i = 0; i < v->effort_count && i < VO2_MAX_CYCLES; i++) {
        const vo2_effort_t *e = &v->efforts[i];
        t->t_hr90 += e->t_hr90;
        p_sum += e->p_sum;
        p_time += e->p_time;
        float p;
        if (vo2_effort_power(e, &p)) {
            if (with_power == 0) first = p;
            last = p;
            with_power++;
        }
    }
    if (p_time >= 1) t->p_mean = p_sum / p_time;
    if (with_power >= 2 && first > 0) {
        t->drop_pct = (last - first) / first * 100;
        t->drop_valid = true;
    }
}
