// Partition locale (non versionnée : œuvre protégée). Incluse par buzzer_test.c si présente.
#pragma once

// Mesures 1-5 (intro, noire = 120)
static const note_t intro[] = {
    {FS4,3},{FS4,1},{FS4,2},{E4,2},{E4,2},{E4,2},{D4,2},{E4,2},
    {FS4,2},{G4,2},{FS4,2},{E4,2},{FS4,2},{G4,2},{A4,2},{B4,2},
    {D5,2},{B4,2},{A4,2},{G4,2},{FS4,2},{E4,3},{E4,1},{E4,1},
    {FS4,3},{FS4,1},{FS4,2},{FS4,2},{D4,2},{FS4,2},{E4,16},
    {A3,3},{A3,1},
};

// Mesures 6-21 (reprise : jouées 2 fois, noire = 120)
static const note_t theme[] = {
    {D4,4},{E4,4},{FS4,4},{G4,4},
    {A4,4},{D5,8},{CS5,3},{B4,1},
    {B4,6},{A4,4},{GS4,2},{A4,2},{B4,2},
    {A4,4},{FS4,8},{FS4,3},{FS4,1},
    {FS4,4},{FS4,4},{GS4,4},{AS4,4},
    {B4,10},{B4,2},{CS5,2},{D5,2},
    {E5,10},{B4,2},{B4,2},{D5,2},
    {D5,4},{CS5,4},{B4,4},{A4,4},
    {FS5,10},{G5,2},{FS5,2},{E5,2},
    {D5,8},{B4,4},{D5,4},
    {E5,10},{FS5,2},{E5,2},{D5,2},
    {D5,8},{CS5,4},{A4,4},
    {A5,10},{FS5,2},{G5,2},{A5,2},
    {B5,10},{B4,2},{CS5,2},{D5,2},
    {G5,8},{FS5,8},
    {D5,12},{A3,3},{A3,1},
};

// Mesures 22-29 (2e fin, noire = 80)
static const note_t ending[] = {
    {D5,16},
    {A4,8},{A4,2},{DS4,2},{E4,2},{FS4,2},
    {G4,2},{FS4,2},{G4,2},{A4,2},{B4,16},
    {REST,4},{B4,4},
    {CS5,4},{D5,4},{G5,16},
    {FS5,8},
    {FS5,8},{D5,24},
};

static void play_partition(void)
{
    play_part(intro, sizeof(intro) / sizeof(intro[0]), 120);
    play_part(theme, sizeof(theme) / sizeof(theme[0]), 120);
    play_part(theme, sizeof(theme) / sizeof(theme[0]), 120);
    play_part(ending, sizeof(ending) / sizeof(ending[0]), 80);
}
