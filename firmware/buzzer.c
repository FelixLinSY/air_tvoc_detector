#include "buzzer.h"
#include "config.h"
#include "py32f002b_reg.h"

/* Musical note frequencies (Hz) tuned to small passive buzzer sweet spot (2..4.2 kHz) */
#define NOTE_C7   2093u
#define NOTE_D7   2349u
#define NOTE_E7   2637u
#define NOTE_G7   3136u
#define NOTE_A7   3520u
#define NOTE_B7   3951u
#define NOTE_C8   4186u

#define ARRAY_LEN(a) ((uint8_t)(sizeof(a) / sizeof((a)[0])))

/* Boot melody (total 2205 ms) synced to lcd_run_boot_marquee():
 *   0..1125 ms : Stage 1 diagonal cascade wave -> ascending pentatonic ripples
 * 1125..2025 ms: Stage 2 ribbon spinner        -> pause + rising triplet build-up
 * 2025..2205 ms: Stage 3 all-segments reveal   -> bright high C8 resolution chime
 */
static const buzzer_note_t k_melody_boot[] = {
    /* Stage 1 cascade (0..1125 ms) */
    { NOTE_C7,  80u }, { 0u,  40u },
    { NOTE_D7,  80u }, { 0u,  40u },
    { NOTE_E7,  80u }, { 0u,  40u },
    { NOTE_G7, 110u }, { 0u, 130u },
    { NOTE_E7,  70u }, { 0u,  35u },
    { NOTE_G7,  70u }, { 0u,  35u },
    { NOTE_A7,  90u }, { 0u, 225u },
    /* Stage 2 spinner build-up (1125..2025 ms) */
    { 0u,      350u },
    { NOTE_G7,  70u }, { 0u,  40u },
    { NOTE_A7,  70u }, { 0u,  40u },
    { NOTE_B7,  80u }, { 0u, 250u },
    /* Stage 3 all-segments flash reveal (2025..2205 ms) */
    { NOTE_C8, 180u }
};

/* Alarm switch ON: crisp rising 2-tone */
static const buzzer_note_t k_melody_alarm_on[] = {
    { 2400u, 65u }, { 0u, 35u }, { 3400u, 95u }
};

/* Alarm switch OFF: crisp falling 2-tone */
static const buzzer_note_t k_melody_alarm_off[] = {
    { 3200u, 65u }, { 0u, 35u }, { 2000u, 105u }
};

/* Plan 1 Orange entry one-shot reminder: warm 2-tone chime */
static const buzzer_note_t k_melody_orange_alert[] = {
    { NOTE_E7, 70u }, { 0u, 70u }, { NOTE_G7, 90u }
};

/* 5-click zero-calibration cues */
static const buzzer_note_t k_melody_cal_start[] = {
    { NOTE_E7, 60u }, { 0u, 50u }, { NOTE_A7, 60u }
};

static const buzzer_note_t k_melody_cal_cancel[] = {
    { 2800u, 60u }, { 0u, 30u }, { 1900u, 80u }
};

static const buzzer_note_t k_melody_cal_done[] = {
    { NOTE_C7, 70u }, { NOTE_E7, 70u }, { NOTE_G7, 160u }
};

/* Soft descending power-off farewell */
static const buzzer_note_t k_melody_poweroff[] = {
    { NOTE_G7, 70u }, { 0u, 20u }, { NOTE_C7, 110u }
};

typedef struct {
    const buzzer_note_t *notes;
    uint8_t              len;
    uint8_t              idx;
    uint16_t             rem_ms;
} note_player_t;

static volatile bool           s_alarm_enabled = true;
static volatile buzzer_alarm_t s_alarm_mode    = BUZZER_ALARM_OFF;
static volatile uint16_t       s_alarm_cnt     = 0u;
static volatile bool           s_alarm_on      = false;
static volatile bool           s_pwm_active    = false;
static volatile uint16_t       s_cur_freq      = 0u;

static buzzer_note_t           s_single_note   = { BUZZER_KEY_FREQ_HZ, 0u };
static volatile note_player_t  s_ui_player;
static volatile note_player_t  s_alert_player;

static void pwm_drive(uint16_t freq_hz) {
    if (freq_hz == 0u) {
        if (s_pwm_active) {
            s_pwm_active = false;
            TIM1->CCER &= ~(1u << 12);
            TIM1->CR1  &= ~1u;
        }
        return;
    }

    if (freq_hz < 400u)   freq_hz = 400u;
    if (freq_hz > 10000u) freq_hz = 10000u;

    if (freq_hz != s_cur_freq) {
        s_cur_freq = freq_hz;
        uint32_t period = 1000000u / freq_hz;
        TIM1->ARR  = period - 1u;
        TIM1->CCR4 = period >> 1;
        TIM1->EGR  = 1u; /* Latch ARR & CCR4 shadow registers immediately */
    }
    if (!s_pwm_active) {
        s_pwm_active = true;
        TIM1->CNT  = 0u;
        TIM1->CCER |= (1u << 12); /* CC4E */
        TIM1->BDTR |= (1u << 15); /* MOE */
        TIM1->CR1  |= 1u;         /* CEN */
    }
}

static void player_stop(volatile note_player_t *p) {
    p->notes  = 0;
    p->len    = 0u;
    p->idx    = 0u;
    p->rem_ms = 0u;
}

static void player_start(volatile note_player_t *p, const buzzer_note_t *notes, uint8_t len) {
    if (!notes || len == 0u) {
        player_stop(p);
        return;
    }
    p->notes  = notes;
    p->len    = len;
    p->idx    = 0u;
    p->rem_ms = notes[0].duration_ms;
}

static bool player_tick(volatile note_player_t *p, uint16_t *out_freq) {
    while (p->notes != 0 && p->idx < p->len && p->rem_ms == 0u) {
        p->idx++;
        if (p->idx < p->len) {
            p->rem_ms = p->notes[p->idx].duration_ms;
        }
    }
    if (p->notes == 0 || p->idx >= p->len) {
        p->notes = 0;
        return false;
    }
    *out_freq = p->notes[p->idx].freq_hz;
    p->rem_ms--;
    if (p->rem_ms == 0u) {
        p->idx++;
        if (p->idx < p->len) {
            p->rem_ms = p->notes[p->idx].duration_ms;
        } else {
            p->notes = 0;
        }
    }
    return true;
}

void buzzer_init(void) {
    RCC->IOPENR  |= RCC_IOPENR_GPIOAEN;
    RCC->APBENR2 |= RCC_APBENR2_TIM1EN;

    /* PA7 = TIM1_CH4 (AF2) -> drives Q4 -> passive buzzer */
    gpio_config(GPIOA, 7u, GPIO_MODE_AF, GPIO_PUPD_NONE, 2u);

    TIM1->CR1   = 0u;
    TIM1->PSC   = 23u;       /* 24 MHz / 24 = 1 MHz timer tick */
    TIM1->ARR   = 332u;      /* Default ~3003 Hz */
    TIM1->CCR4  = 166u;      /* 50% duty cycle */
    TIM1->CCMR2 = 0x6800u;   /* OC4M = PWM mode 1 + OC4PE */
    TIM1->CCER  = 0u;
    TIM1->BDTR  = 0x8000u;   /* MOE */
    TIM1->EGR   = 1u;        /* UG */

    s_alarm_enabled = (DEFAULT_ALARM_ENABLED != 0);
    s_alarm_mode    = BUZZER_ALARM_OFF;
    s_alarm_cnt     = 0u;
    s_alarm_on      = false;
    s_pwm_active    = false;
    s_cur_freq      = 3003u;
    player_stop(&s_ui_player);
    player_stop(&s_alert_player);
}

void buzzer_set_alarm_enabled(bool enabled) {
    __disable_irq();
    s_alarm_enabled = enabled;
    if (!enabled) {
        player_stop(&s_alert_player);
        s_alarm_on  = false;
        s_alarm_cnt = 0u;
        if (s_ui_player.notes == 0) {
            pwm_drive(0u);
        }
    } else if (s_alarm_mode != BUZZER_ALARM_OFF) {
        /* Delay first periodic pulse slightly so toggle chime finishes cleanly */
        s_alarm_on  = false;
        s_alarm_cnt = 1200u;
    }
    __enable_irq();
}

bool buzzer_is_alarm_enabled(void) {
    return s_alarm_enabled;
}

void buzzer_set_alarm(buzzer_alarm_t mode) {
    __disable_irq();
    if (s_alarm_mode != mode) {
        s_alarm_mode = mode;
        if (mode == BUZZER_ALARM_OFF) {
            s_alarm_on  = false;
            s_alarm_cnt = 0u;
            if (s_ui_player.notes == 0 && s_alert_player.notes == 0) {
                pwm_drive(0u);
            }
        } else {
            /* Continuous Red alarm supersedes any pending Orange reminder */
            player_stop(&s_alert_player);
            s_alarm_on  = true;
            s_alarm_cnt = (mode == BUZZER_ALARM_FAST) ? ALARM_FAST_ON_MS : ALARM_SLOW_ON_MS;
        }
    }
    __enable_irq();
}

void buzzer_trigger_orange_alert(void) {
    __disable_irq();
    if (s_alarm_enabled) {
        player_start(&s_alert_player, k_melody_orange_alert, ARRAY_LEN(k_melody_orange_alert));
    }
    __enable_irq();
}

void buzzer_stop_alarms(void) {
    __disable_irq();
    s_alarm_mode = BUZZER_ALARM_OFF;
    s_alarm_on   = false;
    s_alarm_cnt  = 0u;
    player_stop(&s_alert_player);
    if (s_ui_player.notes == 0) {
        pwm_drive(0u);
    }
    __enable_irq();
}

void buzzer_play_ui_melody(const buzzer_note_t *notes, uint8_t len) {
    __disable_irq();
    player_start(&s_ui_player, notes, len);
    if (notes && len > 0u && notes[0].duration_ms > 0u) {
        pwm_drive(notes[0].freq_hz);
    }
    __enable_irq();
}

void buzzer_tone(uint16_t freq_hz, uint16_t duration_ms) {
    __disable_irq();
    s_single_note.freq_hz     = freq_hz;
    s_single_note.duration_ms = duration_ms;
    if (duration_ms > 0u) {
        player_start(&s_ui_player, &s_single_note, 1u);
        pwm_drive(freq_hz);
    } else {
        player_stop(&s_ui_player);
        pwm_drive(0u);
    }
    __enable_irq();
}

void buzzer_beep(uint16_t duration_ms) {
    buzzer_tone(BUZZER_KEY_FREQ_HZ, duration_ms);
}

void buzzer_play_boot_melody(void) {
    buzzer_play_ui_melody(k_melody_boot, ARRAY_LEN(k_melody_boot));
}

void buzzer_play_alarm_toggle(bool enabled) {
    if (enabled) {
        buzzer_play_ui_melody(k_melody_alarm_on, ARRAY_LEN(k_melody_alarm_on));
    } else {
        buzzer_play_ui_melody(k_melody_alarm_off, ARRAY_LEN(k_melody_alarm_off));
    }
}

void buzzer_play_cal_start(void) {
    buzzer_play_ui_melody(k_melody_cal_start, ARRAY_LEN(k_melody_cal_start));
}

void buzzer_play_cal_cancel(void) {
    buzzer_play_ui_melody(k_melody_cal_cancel, ARRAY_LEN(k_melody_cal_cancel));
}

void buzzer_play_cal_done(void) {
    buzzer_play_ui_melody(k_melody_cal_done, ARRAY_LEN(k_melody_cal_done));
}

void buzzer_play_poweroff(void) {
    buzzer_play_ui_melody(k_melody_poweroff, ARRAY_LEN(k_melody_poweroff));
}

void buzzer_tick_1ms(void) {
    uint16_t freq = 0u;

    /* 1. UI feedback melodies & key beeps always have highest priority */
    if (player_tick(&s_ui_player, &freq)) {
        pwm_drive(freq);
        return;
    }

    /* 2. Autonomous CO2 alerts obey alarm switch */
    if (!s_alarm_enabled) {
        player_stop(&s_alert_player);
        pwm_drive(0u);
        return;
    }

    if (player_tick(&s_alert_player, &freq)) {
        pwm_drive(freq);
        return;
    }

    if (s_alarm_mode == BUZZER_ALARM_OFF) {
        pwm_drive(0u);
        return;
    }

    if (s_alarm_cnt > 0u) {
        s_alarm_cnt--;
    }
    if (s_alarm_cnt == 0u) {
        s_alarm_on = !s_alarm_on;
        if (s_alarm_mode == BUZZER_ALARM_FAST) {
            s_alarm_cnt = s_alarm_on ? ALARM_FAST_ON_MS : ALARM_FAST_OFF_MS;
        } else {
            s_alarm_cnt = s_alarm_on ? ALARM_SLOW_ON_MS : ALARM_SLOW_OFF_MS;
        }
    }

    if (s_alarm_on) {
        pwm_drive((s_alarm_mode == BUZZER_ALARM_FAST) ? ALARM_FAST_FREQ_HZ : ALARM_RED_FREQ_HZ);
    } else {
        pwm_drive(0u);
    }
}
