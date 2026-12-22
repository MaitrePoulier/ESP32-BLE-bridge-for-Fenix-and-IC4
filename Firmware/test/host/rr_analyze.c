// Offline check of the RR intervals recorded by the bridge (console "hrm rr dump"): integrity of the series and DFA α1
// with the code of the firmware (main/ui/ui_calc.c).
//   gcc -std=c11 -D_DEFAULT_SOURCE -O2 -Imain/ui test/host/rr_analyze.c main/ui/ui_calc.c -lm -o /tmp/rr_analyze
//   /tmp/rr_analyze dump.txt [csv_out] [old]
//   old: the input as before 2026-12-21 (no check against the heart rate of the frame, no deletion around the frames
//   without RR), to compare.
// dump.txt: output of "hrm rr dump" (lines "t_ms,hr,rr_raw", rr_raw in 1/1024 s, 0 for a frame without RR).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ui_calc.h"

#define MAX_E 70000

typedef struct { unsigned t, hr, raw; } entry_t;
static entry_t E[MAX_E];
static float rr_ms[MAX_E];
static unsigned rr_t[MAX_E];

static int cmp_float(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s dump.txt [alpha.csv]\n", argv[0]); return 1; }
    FILE *f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }
    char line[128];
    int n = 0, repeats = 0;
    while (fgets(line, sizeof(line), f) && n < MAX_E) {
        // t_ms,hr,rr_raw[,kept]: kept = 0 for a repeat of the previous RR dropped by the firmware (HrmClient.c)
        unsigned t, hr, raw, kept = 1;
        if (sscanf(line, "%u,%u,%u,%u", &t, &hr, &raw, &kept) < 3) continue;
        if (!kept) { repeats++; continue; }
        E[n++] = (entry_t){t, hr, raw};
    }
    fclose(f);
    if (repeats) printf("Repeats dropped by the firmware: %d\n", repeats);
    if (n == 0) { fprintf(stderr, "no entry\n"); return 1; }

    // Frames (same reception time), RR per frame, frames without RR, time gaps between frames
    int frames = 0, empty = 0, nrr = 0, per_frame[8] = {0};
    unsigned gaps_15 = 0, gaps_3 = 0, max_gap = 0;
    unsigned prev_t = 0;
    for (int i = 0; i < n;) {
        int j = i, k = 0;
        while (j < n && E[j].t == E[i].t) { if (E[j].raw) { rr_ms[nrr] = E[j].raw * 1000.0f / 1024; rr_t[nrr] = E[j].t; nrr++; k++; } j++; }
        if (k == 0) empty++;
        per_frame[k < 7 ? k : 7]++;
        if (frames) {
            const unsigned g = E[i].t - prev_t;
            if (g > max_gap) max_gap = g;
            if (g > 1500) gaps_15++;
            if (g > 3000) gaps_3++;
        }
        prev_t = E[i].t;
        frames++;
        i = j;
    }
    const double span = (E[n - 1].t - E[0].t) / 1000.0;
    double sum_rr = 0;
    for (int i = 0; i < nrr; i++) sum_rr += rr_ms[i];
    printf("Recording: %.0f s, %d frames (%.2f per s), %d without RR, %d RR intervals\n", span, frames, frames / span,
           empty, nrr);
    printf("RR per frame: 0:%d 1:%d 2:%d 3:%d 4+:%d\n", per_frame[0], per_frame[1], per_frame[2], per_frame[3],
           per_frame[4] + per_frame[5] + per_frame[6] + per_frame[7]);
    printf("Sum of the RR: %.0f s for %.0f s of recording (%.1f %%): %s\n", sum_rr / 1000, span, 100 * sum_rr / 1000 / span,
           fabs(sum_rr / 1000 - span) < 0.02 * span ? "no beat lost" : "BEATS MISSING (or extra)");
    printf("Gaps between frames: max %u ms, %u over 1.5 s, %u over 3 s\n", max_gap, gaps_15, gaps_3);

    // Beat to beat: RR statistics and deviations from the local median (11 beats), as the correction of the firmware
    float sorted[MAX_E > 11 ? 11 : 11];
    int dev[5] = {0};
    const float lim[5] = {0.05f, 0.10f, 0.15f, 0.20f, 0.30f};
    double mean = sum_rr / nrr, sd = 0, rmssd = 0;
    for (int i = 0; i < nrr; i++) sd += (rr_ms[i] - mean) * (rr_ms[i] - mean);
    for (int i = 1; i < nrr; i++) rmssd += (rr_ms[i] - rr_ms[i - 1]) * (rr_ms[i] - rr_ms[i - 1]);
    for (int i = 5; i + 5 < nrr; i++) {
        memcpy(sorted, &rr_ms[i - 5], sizeof(sorted));
        qsort(sorted, 11, sizeof(float), cmp_float);
        const float d = fabsf(rr_ms[i] - sorted[5]) / sorted[5];
        for (int k = 0; k < 5; k++) if (d > lim[k]) dev[k]++;
    }
    printf("RR: mean %.0f ms (%.0f bpm), SD %.0f ms, RMSSD %.0f ms\n", mean, 60000 / mean, sqrt(sd / nrr),
           sqrt(rmssd / (nrr - 1)));
    printf("Beats away from the median of 11: >5 %% %d (%.1f %%), >10 %% %d (%.1f %%), >15 %% %d (%.1f %%), "
           ">20 %% %d (%.1f %%), >30 %% %d\n", dev[0], 100.0 * dev[0] / nrr, dev[1], 100.0 * dev[1] / nrr, dev[2],
           100.0 * dev[2] / nrr, dev[3], 100.0 * dev[3] / nrr, dev[4]);

    // DFA α1 as in the bridge: input checks and correction (rr_input), 2-minute window, every 5 s
    static rr_proc_t p;
    static float w[RR_RING], scratch[RR_RING];
    rr_reset(&p);
    const bool old = argc > 3 && strcmp(argv[3], "old") == 0;
    FILE *out = argc > 2 && strcmp(argv[2], "-") != 0 ? fopen(argv[2], "w") : NULL;
    if (out) fprintf(out, "t_s,hr,alpha1,artifacts_pct,beats\n");
    printf("\n  t (s)   HR  alpha1  artifacts %%\n");
    unsigned next = E[0].t + 5000;
    double a_sum = 0, a_sq = 0; int a_n = 0;
    double r_sum = 0, r_sq = 0; int r_n = 0;     // Reliable windows (artifacts <= ALPHA_ART_MAX)
    float a_prev = -1; double jump_sum = 0; int jumps = 0;
    for (int i = 0; i < n; i++) {
        const uint16_t ms = (uint16_t)lroundf(E[i].raw * 1000.0f / 1024);
        if (old) { if (ms) rr_add(&p, ms); }
        else rr_input(&p, E[i].t, ms, (uint8_t)E[i].hr);
        if (E[i].t < next) continue;
        next += 5000;
        float art, a;
        const int m = rr_window(&p, w, &art);
        float win_ms = 0;
        for (int k = 0; k < m; k++) win_ms += w[k];
        // Full 2-minute windows only (time of the recording: the deleted intervals are not in w)
        if (E[i].t - E[0].t < RR_WINDOW_MS + 5000 || !calc_dfa_alpha1(w, m, scratch, &a)) continue;
        const float hr = 60000.0f * m / win_ms;
        if (out) fprintf(out, "%.0f,%.0f,%.3f,%.1f,%d\n", (E[i].t - E[0].t) / 1000.0, hr, a, art, m);
        if ((a_n % 6) == 0) printf("  %5.0f  %3.0f   %.2f     %.1f\n", (E[i].t - E[0].t) / 1000.0, hr, a, art);
        a_sum += a; a_sq += a * a; a_n++;
        if (art <= ALPHA_ART_MAX) { r_sum += a; r_sq += a * a; r_n++; }
        if (a_prev >= 0) { jump_sum += fabsf(a - a_prev); jumps++; }
        a_prev = a;
    }
    if (out) fclose(out);
    if (a_n) {
        const double am = a_sum / a_n;
        printf("alpha1 over %d windows: mean %.2f, SD %.2f, mean change from one 5 s value to the next %.3f\n", a_n, am,
               sqrt(a_sq / a_n - am * am), jumps ? jump_sum / jumps : 0);
        if (r_n) {
            const double rm = r_sum / r_n;
            printf("reliable windows (artifacts <= %.0f %%): %d of %d, alpha1 mean %.2f, SD %.2f\n", ALPHA_ART_MAX, r_n,
                   a_n, rm, sqrt(r_sq / r_n - rm * rm));
        }
    } else {
        printf("Not one full 2-minute window\n");
    }
    return 0;
}
