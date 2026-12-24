#ifndef BUZZER_H
#define BUZZER_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    BUZZER_ALARM_OFF  = 0,
    BUZZER_ALARM_SLOW = 1, /* 50 ms ON / 2950 ms OFF (Plan 1 Red: CO2 >= 1800 ppm) */
    BUZZER_ALARM_FAST = 2  /* 50 ms ON / 950 ms OFF  (optional fast alarm) */
} buzzer_alarm_t;

typedef struct {
    uint16_t freq_hz;      /* 0 = rest (silence), otherwise PWM frequency in Hz */
    uint16_t duration_ms;  /* Duration in ms */
} buzzer_note_t;

void buzzer_init(void);

/* Enable or disable autonomous CO2 alarms (controlled by double-click + Speaker icon) */
void buzzer_set_alarm_enabled(bool enabled);
bool buzzer_is_alarm_enabled(void);

/* Continuous periodic CO2 alarm & one-shot CO2 alert melody (both respect alarm_enabled) */
void buzzer_set_alarm(buzzer_alarm_t mode);
void buzzer_trigger_orange_alert(void);
void buzzer_stop_alarms(void);

/* Non-blocking UI feedback sounds & preset melodies (always audible) */
void buzzer_beep(uint16_t duration_ms);
void buzzer_tone(uint16_t freq_hz, uint16_t duration_ms);
void buzzer_play_ui_melody(const buzzer_note_t *notes, uint8_t len);

void buzzer_play_boot_melody(void);
void buzzer_play_alarm_toggle(bool enabled);
void buzzer_play_cal_start(void);
void buzzer_play_cal_cancel(void);
void buzzer_play_cal_done(void);
void buzzer_play_poweroff(void);

/* Call every 1 ms from SysTick_Handler */
void buzzer_tick_1ms(void);

#endif /* BUZZER_H */
