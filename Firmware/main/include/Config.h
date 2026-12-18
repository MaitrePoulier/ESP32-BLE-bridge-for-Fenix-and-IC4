#ifndef _GENERAL_H_
#define _GENERAL_H_
    #include <stdint.h>
    #include "esp_random.h"

    //********************* Audio (I2S to the mezzanine) *********************
    #define I2S_WS      26   // LRCK (WSEL)
    #define I2S_SD      25   // DATA OUT
    #define I2S_SCK     27   // BCLK

    //********************* Buzzer *********************
    #define BUZZER_PIN  32   // Piezo PKMCS1818E20A0-R1 to GND (LEDC PWM)

    //********************* Battery *********************
    #define BattPin     39   // GPIO39 = ADC1 channel 3

    // ADC calibration characteristics
    // Mutimeter say 3.629V, reading of the ESP32 say 3.680 so: 0.9861413
    #define CALIBRATION_FACTOR 0.9861413f

    //********************* Screen MHS 4.0" (ST7796S + XPT2046) *********************
    // (was lib/Config/User_Setup.h of TFT_eSPI)
    // Landscape, same as tft.setRotation(3)
    #define SCREEN_WIDTH   480
    #define SCREEN_HEIGHT  320

    // VSPI native pins (IO_MUX) -> allows 80 MHz
    #define TFT_MISO  19
    #define TFT_MOSI  23
    #define TFT_SCLK  18
    #define TFT_CS     5   // Chip select control pin
    #define TFT_DC     4   // Data Command control pin
    #define TFT_RST   33   // Reset pin
    #define TOUCH_CS   2   // Chip select pin (T_CS) of touch screen

    #define SPI_FREQUENCY        80000000
    #define SPI_TOUCH_FREQUENCY   2500000

    //********************* Time of day (WiFi + SNTP) *********************
    // 3 servers (CONFIG_LWIP_SNTP_MAX_SERVERS): lwIP asks the next one when a request gets no answer. With only
    // pool.ntp.org, 1 boot in 40 had no time (no answer within the 30 s of the sync)
    #define SNTP_SERVER_1  "pool.ntp.org"
    #define SNTP_SERVER_2  "time.google.com"
    #define SNTP_SERVER_3  "time.cloudflare.com"
    #define TIMEZONE     "EST5EDT,M3.2.0,M11.1.0"

    //********************* IC4 Bridge (BLE) *********************
    // Peripheral (server): what the Fenix 8 and the IC4 console see
    #define BRIDGE_NAME             "IC4 Bridge"
    #define BRIDGE_APPEARANCE       0x0484          // Cycling: power sensor
    #define BRIDGE_MANUFACTURER     "ESP32-Base-IC4" // Device Information (0x180A)
    #define BRIDGE_MODEL            "IC4 Bridge"
    #define BRIDGE_MAX_CLIENTS      3               // Simultaneous centrals (Fenix, nRF Connect...)
    #define CPS_NOTIFY_PERIOD_MS    1000            // Cycling Power and CSC Measurements: 1 Hz
    // Wheel revolutions synthesised from the IC4 speed (speed and distance on the watch). The watch must use the same
    // wheel size: Fenix, Sensors > IC4 Bridge (speed) > Wheel Size > Manual, 2096 mm.
    #define WHEEL_CIRCUMFERENCE_MM  2096            // 700x23C

    // Central (client): Schwinn IC4, FTMS
    #define IC4_NAME                "IC Bike"       // Advertised name (with the FTMS service 0x1826)
    #define IC4_SCAN_TIMEOUT_MS     10000           // One scan; then retry with the backoff
    #define IC4_CONNECT_TIMEOUT_MS  10000
    #define FTMS_TIMEOUT_MS         3000            // No Indoor Bike Data: power 0, crank data frozen
    #define IC4_DATA_LOST_MS        15000           // Connected without data that long: disconnect and reconnect
    #define HR_TIMEOUT_MS           5000            // No heart rate that long: no value shown, no notification

    // Central (client): Garmin HRM 600, Heart Rate 0x180D. Its address is saved in NVS at the first connection
    // (console "hrm forget" erases it); without a saved address, the advertised name must start with one of these.
    // Never: the IC4, a bridge, a watch broadcasting the heart rate (excluded by name, services and appearance).
    #define HRM_NAME_PREFIXES       { "HRM 600", "HRM600" }
    #define HRM_SCAN_TIMEOUT_MS     10000
    #define HRM_CONNECT_TIMEOUT_MS  10000
    #define HRM_DATA_LOST_MS        15000           // Connected without heart rate that long: disconnect and reconnect

    // Distance tile: distance integrated from the IC4 speed, back to 0 after this long without pedalling
    #define DISTANCE_RESET_IDLE_MS  (10 * 60 * 1000)

    // Reconnection backoff (IC4, HRM 600): 1 s, 2 s, 4 s... 30 s max
    #define BLE_BACKOFF_MIN_MS      1000
    #define BLE_BACKOFF_MAX_MS      30000

    // Heart rate zones, interval and LT1 test settings of the screen: main/ui (saved in flash, partition nvs_ui)

    //Define the random number source
    //static inline int32_t console_random(void){return rng_read();}
    static inline int32_t console_random(void){return esp_random();}  //if not on STM32F753

#endif
