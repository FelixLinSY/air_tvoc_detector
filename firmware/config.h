#ifndef CONFIG_H
#define CONFIG_H

/* ==================== CO2 Alarm & Color Bar Thresholds (ppm) ==================== */
/* Plan 1 (Home / Study practical profile) with 50 ppm hysteresis:
 *   < 800          : Green, silent
 *   800  .. 1199   : Yellow, silent
 *   1200 .. 1799   : Orange, silent continuous + one-shot double beep on entering Orange
 *   >= 1800        : Red, slow periodic beep (50 ms ON / 2950 ms OFF)
 * De-escalation uses CO2_HYSTERESIS_PPM (750 / 1150 / 1750) to prevent chatter.
 */
#define CO2_THRESH_YELLOW        800u
#define CO2_THRESH_ORANGE        1200u
#define CO2_THRESH_RED           1800u
#define CO2_HYSTERESIS_PPM       50u

#define ALARM_SLOW_ON_MS         50u
#define ALARM_SLOW_OFF_MS        2950u
#define ALARM_FAST_ON_MS         50u
#define ALARM_FAST_OFF_MS        950u

#define BUZZER_KEY_FREQ_HZ       3000u   /* Key press tick pitch (Hz) */
#define ALARM_RED_FREQ_HZ        3520u   /* Plan 1 Red periodic alarm pitch (A7) */
#define ALARM_FAST_FREQ_HZ       3951u   /* Optional fast alarm pitch (B7) */

/* ==================== Boot LCD Marquee Animation & Sound ==================== */
#define BOOT_MARQUEE_ENABLED     1
#define BOOT_MARQUEE_STEP_MS     75u
#define BOOT_SOUND_ENABLED       1       /* 1 = play boot melody synced with LCD marquee */

/* ==================== MH-Z19B UART Sensor ==================== */
#define MHZ19_BAUDRATE           9600u
#define MHZ19_POLL_INTERVAL_MS   1000u
#define MHZ19_TIMEOUT_MS         5000u   /* Show "----" if no valid frame for 5s */
#define MHZ19_ENABLE_ABC_ON_BOOT 1       /* 1 = enable MH-Z19B 24h auto-baseline, 0 = disable */
#define MHZ19_ZERO_CAL_COUNTDOWN 3u      /* 5-click zero-cal cancellable countdown (seconds) */

/* ==================== Temperature / Humidity / Battery ==================== */
#define TEMP_OFFSET_C            0.0f    /* Fine-tune temperature offset in degrees C */
#define DEFAULT_DEG_F            0       /* 0 = Celsius, 1 = Fahrenheit */
#define DEFAULT_ALARM_ENABLED    1       /* 1 = speaker ON at boot, 0 = muted */
#define VBAT_SHUTDOWN_MV         3150u   /* Auto power-off below 3.15V on battery */
#define BUTTON_LONG_PRESS_MS     1500u   /* Hold 1.5s to power off / wake from charge screen */

#endif /* CONFIG_H */
