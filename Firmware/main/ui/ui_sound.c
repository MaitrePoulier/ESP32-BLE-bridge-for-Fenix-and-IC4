// Sounds of the user interface (see ui_sound.h). Notes in the calibrated range of the buzzer (C6 to D#8).
#include "ui_sound.h"
#include "Buzzer.h"

#define PLAY(m) Buzzer_play(m, sizeof(m) / sizeof(m[0]))

static const buzzer_note_t CLICK[]   = {{NOTE_A7, 12}};
static const buzzer_note_t REACHED[] = {{NOTE_A7, 90}, {BUZZER_REST, 60}, {NOTE_A7, 90}};
static const buzzer_note_t ABOVE[]   = {{NOTE_C8, 150}, {NOTE_G7, 150}, {NOTE_C8, 150}, {NOTE_G7, 150}};
static const buzzer_note_t BELOW[]   = {{NOTE_G7, 150}, {NOTE_C8, 150}, {NOTE_G7, 150}, {NOTE_C8, 150}};
static const buzzer_note_t GO[]      = {{NOTE_C7, 120}, {NOTE_E7, 120}, {NOTE_G7, 220}};
static const buzzer_note_t REST[]    = {{NOTE_G7, 120}, {NOTE_E7, 120}, {NOTE_C7, 220}};
static const buzzer_note_t STAGE[]   = {{NOTE_C8, 100}, {BUZZER_REST, 60}, {NOTE_C8, 100}, {BUZZER_REST, 60},
                                        {NOTE_C8, 100}};
static const buzzer_note_t COUNT[]   = {{NOTE_E7, 80}};
static const buzzer_note_t MEASURE[] = {{NOTE_E7, 150}};
static const buzzer_note_t DONE[]    = {{NOTE_C7, 130}, {NOTE_E7, 130}, {NOTE_G7, 130}, {NOTE_C8, 400}};
static const buzzer_note_t LOST[]    = {{NOTE_C6, 300}, {BUZZER_REST, 100}, {NOTE_C6, 300}};

void Sound_click(void)   { PLAY(CLICK); }
void Sound_reached(void) { PLAY(REACHED); }
void Sound_above(void)   { PLAY(ABOVE); }
void Sound_below(void)   { PLAY(BELOW); }
void Sound_go(void)      { PLAY(GO); }
void Sound_count(void)   { PLAY(COUNT); }
void Sound_rest(void)    { PLAY(REST); }
void Sound_stage(void)   { PLAY(STAGE); }
void Sound_measure(void) { PLAY(MEASURE); }
void Sound_done(void)    { PLAY(DONE); }
void Sound_lost(void)    { PLAY(LOST); }
