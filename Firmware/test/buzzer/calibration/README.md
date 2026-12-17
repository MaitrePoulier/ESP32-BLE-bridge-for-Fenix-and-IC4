# Calibration du volume du buzzer

Mesure au micro (webcam Logitech C922 posée à côté du buzzer) du niveau pondéré A de chaque note, puis
ajustement du rapport cyclique PWM pour un volume constant. Le firmware de `test/buzzer` doit être flashé
(mode commande `T <freq> <duty> <ms>` sur l'UART).

Dépendances : `numpy`, `pyserial`, `parecord` (PipeWire/PulseAudio). Adapter `SRC` (source micro, `pactl list short sources`).

1. `python measure.py duties.json mesures.json` : duties.json = `{"fréquence": duty_13_bits, ...}` ;
   affiche le niveau (dBA relatif) et la justesse (cents par rapport à la fréquence demandée).
2. `python secant.py <cible_dBA> dA.json mA.json dB.json mB.json nouveau.json` : nouvelle estimation à
   partir des deux derniers passages. Trois ou quatre passages suffisent (±1,5 dB).
3. Recopier les duties dans `main/buzzer_cal.h` (test) et `cal_duty[]` de `Firmware/main/Buzzer.c`.

Calibration du 2026-12-16 : notes C6 à D#8 (La = 440 Hz), cible 42 dBA au micro.
