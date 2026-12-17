#ifndef _BUZZER_H_
#define _BUZZER_H_

    #include <stdint.h>
    #include <stddef.h>

    #ifdef __cplusplus
        extern "C" {
    #endif

    // Piezo buzzer Murata PKMCS1818E20A0-R1 (passive) between BUZZER_PIN and GND, driven by LEDC PWM.
    // Equal temperament tuned on A4 = 440 Hz; notes are MIDI numbers (A4 = 69, one step = one semitone).
    // The volume is calibrated per note (microphone measurement): constant loudness from G#6 to D#8.
    // Below G#6 the buzzer cannot reach that level (3 to 6 dB weaker); usable range: C6 (84) to D#8 (111).
    // Playback runs in its own task: the calls never block, a new call interrupts what is playing.

    #define BUZZER_REST  0          // Silence in a melody

    // MIDI numbers of the useful octaves (C6 = 84 ... D#8 = 111)
    enum {
        NOTE_C6 = 84, NOTE_CS6, NOTE_D6, NOTE_DS6, NOTE_E6, NOTE_F6, NOTE_FS6, NOTE_G6, NOTE_GS6, NOTE_A6, NOTE_AS6, NOTE_B6,
        NOTE_C7,      NOTE_CS7, NOTE_D7, NOTE_DS7, NOTE_E7, NOTE_F7, NOTE_FS7, NOTE_G7, NOTE_GS7, NOTE_A7, NOTE_AS7, NOTE_B7,
        NOTE_C8,      NOTE_CS8, NOTE_D8, NOTE_DS8,
    };

    typedef struct {
        uint8_t note;   // MIDI number, BUZZER_REST for a silence
        uint16_t ms;    // Duration (a 20 ms gap is added after each note so repeated notes stay distinct)
    } buzzer_note_t;

    void Buzzer_init(void);

    // Frequency (Hz) of a MIDI note, A4 = 440 Hz
    float Buzzer_noteFreq(uint8_t note);

    // Plays a melody once; the array must stay valid while playing (static const)
    void Buzzer_play(const buzzer_note_t *notes, size_t count);

    // Plays one note
    void Buzzer_note(uint8_t note, uint16_t ms);

    // Plays any frequency (Hz), volume interpolated from the calibration
    void Buzzer_tone(uint16_t freq_hz, uint16_t ms);

    void Buzzer_stop(void);

    #ifdef __cplusplus
    }
    #endif

#endif
