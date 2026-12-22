// Sounds of the user interface (piezo buzzer, Buzzer.c). Never blocks; a new sound interrupts the one playing.
#ifndef _UI_SOUND_H_
#define _UI_SOUND_H_

    #ifdef __cplusplus
        extern "C" {
    #endif

    void Sound_click(void);         // Button pressed (short tick)
    void Sound_reached(void);       // In the target range: bip bip
    void Sound_above(void);         // Above the target: ti! du! ti! du! (high-low, Garmin-like)
    void Sound_below(void);         // Below the target: du! ti! du! ti! (low-high)
    void Sound_go(void);            // Phase that starts an effort (rising)
    void Sound_count(void);         // Countdown before an effort (3, 2, 1): one short beep
    void Sound_rest(void);          // Rest phase (falling)
    void Sound_stage(void);         // New LT1 stage (new target power)
    void Sound_measure(void);       // End of the stabilisation minute: the measure starts
    void Sound_done(void);          // Intervals or LT1 test finished
    void Sound_lost(void);          // IC4 or heart rate lost while riding

    #ifdef __cplusplus
    }
    #endif

#endif
