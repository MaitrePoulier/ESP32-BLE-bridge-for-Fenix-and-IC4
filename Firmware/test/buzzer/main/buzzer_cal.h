// Table de calibration du volume du buzzer PKMCS1818E20A0-R1 (IO32), mesurée au micro (webcam C922)
// sur les notes de la gamme tempérée, La = 440 Hz. Cible : niveau constant (~42 dBA au micro, relatif).
// duty sur 13 bits (4096 = 50 %, le maximum). En dessous de G#6 et à C#8, le buzzer n'atteint pas la cible
// même à 50 % : ces notes restent un peu plus faibles (-3 à -6 dB).
#pragma once
#include <stdint.h>
typedef struct { uint16_t freq; uint16_t duty; } buz_cal_t;
static const buz_cal_t buz_cal[] = {
    {1047, 4096},   // C6  (37.9 dBA)
    {1109, 4096},   // C#6  (38.5 dBA)
    {1175, 4096},   // D6  (37.1 dBA)
    {1245, 4096},   // D#6  (39.1 dBA)
    {1319, 4096},   // E6  (37.7 dBA)
    {1397, 4096},   // F6  (36.3 dBA)
    {1480, 4096},   // F#6  (36.0 dBA)
    {1568, 4096},   // G6  (39.0 dBA)
    {1661, 1453},   // G#6  (42.7 dBA)
    {1760, 1037},   // A6  (42.3 dBA)
    {1865,  581},   // A#6  (43.1 dBA)
    {1976,  206},   // B6  (41.9 dBA)
    {2093,  308},   // C7  (40.8 dBA)
    {2217,  467},   // C#7  (41.1 dBA)
    {2349,  451},   // D7  (41.4 dBA)
    {2489,  310},   // D#7  (42.5 dBA)
    {2637,  136},   // E7  (41.5 dBA)
    {2794,  210},   // F7  (42.3 dBA)
    {2960, 1044},   // F#7  (43.4 dBA)
    {3136, 1497},   // G7  (41.6 dBA)
    {3322, 1348},   // G#7  (41.7 dBA)
    {3520, 1823},   // A7  (42.3 dBA)
    {3729, 1690},   // A#7  (42.3 dBA)
    {3951, 1859},   // B7  (42.3 dBA)
    {4186, 3351},   // C8  (42.2 dBA)
    {4435, 4096},   // C#8  (37.3 dBA)
    {4699, 4096},   // D8  (41.1 dBA)
    {4978, 2730},   // D#8  (43.1 dBA)
};
