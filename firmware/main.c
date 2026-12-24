#include <stdbool.h>
#include <stdint.h>

#include "config.h"
#include "py32f002b_reg.h"
#include "mt05_lcd.h"
#include "lcd_anim.h"
#include "mhz19b.h"
#include "buzzer.h"
#include "sensors.h"

/* ==================== Global Timebase & Backlight PWM ==================== */
static volatile uint32_t g_ms = 0;
static volatile uint8_t  g_bl_duty = 10u; /* 0..10 (200 Hz soft PWM on PB2) */
static volatile uint8_t  g_bl_cnt  = 0u;

void SysTick_Handler(void) {
    g_ms++;
    buzzer_tick_1ms();
}

void TIM14_IRQHandler(void) {
    if (TIM14->SR & 1u) {
        TIM14->SR = 0u;
        sensors_tim14_isr_500us();

        /* 200 Hz software PWM for LCD backlight (PB2 -> Q1 -> BL-) */
        if (g_bl_duty == 0u) {
            GPIOB->BRR = (1u << 2);
            g_bl_cnt = 0u;
        } else {
            g_bl_cnt++;
            if (g_bl_cnt <= g_bl_duty) {
                GPIOB->BSRR = (1u << 2);
            } else {
                GPIOB->BRR = (1u << 2);
            }
            if (g_bl_cnt >= 10u) {
                g_bl_cnt = 0u;
            }
        }
    }
}

void USART1_IRQHandler(void) {
    mhz19b_irq_handler(g_ms);
}

static void delay_us(uint32_t us) {
    /* Calibrated for 24 MHz Cortex-M0+ (~6 cycles per loop = 0.25 us -> *4) */
    volatile uint32_t loops = us * 4u;
    while (loops--) {
        __asm volatile ("nop");
    }
}

static void delay_ms_feed(uint32_t ms) {
    uint32_t start = g_ms;
    while ((uint32_t)(g_ms - start) < ms) {
        iwdg_feed();
    }
}

/* ==================== MT05 LCD IO Callbacks (PA0=DATA, PB0=WR, PB1=CS) ==================== */
static void lcd_cs_write(bool high)   { if (high) GPIOB->BSRR = (1u << 1); else GPIOB->BRR = (1u << 1); }
static void lcd_wr_write(bool high)   { if (high) GPIOB->BSRR = (1u << 0); else GPIOB->BRR = (1u << 0); }
static void lcd_data_write(bool high) { if (high) GPIOA->BSRR = (1u << 0); else GPIOA->BRR = (1u << 0); }

/* ==================== TIM14 (500 us periodic IRQ) ==================== */
static void tim14_init_500us(void) {
    RCC->APBENR2 |= RCC_APBENR2_TIM14EN;
    TIM14->CR1  = 0u;
    TIM14->PSC  = 23u;   /* 24 MHz / 24 = 1 MHz */
    TIM14->ARR  = 499u;  /* 500 us */
    TIM14->DIER = 1u;    /* UIE */
    TIM14->SR   = 0u;
    TIM14->EGR  = 1u;
    nvic_enable_irq(TIM14_IRQn);
    TIM14->CR1  = 1u;
}

/* ==================== Button (PB7, active LOW) Multi-Click & Long-Press ==================== */
typedef enum {
    BTN_EV_NONE = 0,
    BTN_EV_CLICK_1,
    BTN_EV_CLICK_2,
    BTN_EV_CLICK_3,
    BTN_EV_CLICK_5,
    BTN_EV_LONG
} btn_event_t;

static struct {
    bool     raw_prev;
    bool     debounced;
    uint32_t debounce_ms;
    uint32_t press_start_ms;
    uint32_t last_release_ms;
    uint8_t  click_cnt;
    bool     long_fired;
    bool     wait_initial_release;
} s_btn;

static btn_event_t button_poll(uint32_t now) {
    bool pressed = ((GPIOB->IDR & (1u << 7)) == 0u);

    if (s_btn.wait_initial_release) {
        if (!pressed) {
            s_btn.wait_initial_release = false;
            s_btn.debounced = false;
            s_btn.raw_prev = false;
        }
        return BTN_EV_NONE;
    }

    if (pressed != s_btn.raw_prev) {
        s_btn.raw_prev = pressed;
        s_btn.debounce_ms = now;
    }
    if ((uint32_t)(now - s_btn.debounce_ms) >= 25u && pressed != s_btn.debounced) {
        s_btn.debounced = pressed;
        if (pressed) {
            s_btn.press_start_ms = now;
            s_btn.long_fired = false;
            buzzer_beep(40u);
        } else {
            if (!s_btn.long_fired) {
                if (s_btn.click_cnt < 8u) {
                    s_btn.click_cnt++;
                }
                s_btn.last_release_ms = now;
            }
        }
    }

    if (s_btn.debounced && !s_btn.long_fired) {
        if ((uint32_t)(now - s_btn.press_start_ms) >= BUTTON_LONG_PRESS_MS) {
            s_btn.long_fired = true;
            s_btn.click_cnt = 0u;
            return BTN_EV_LONG;
        }
    }

    if (!s_btn.debounced && s_btn.click_cnt > 0u) {
        if ((uint32_t)(now - s_btn.last_release_ms) >= 400u) {
            uint8_t n = s_btn.click_cnt;
            s_btn.click_cnt = 0u;
            if (n == 1u) return BTN_EV_CLICK_1;
            if (n == 2u) return BTN_EV_CLICK_2;
            if (n == 3u) return BTN_EV_CLICK_3;
            if (n == 5u) return BTN_EV_CLICK_5;
        }
    }
    return BTN_EV_NONE;
}

/* ==================== Application State ==================== */
static mt05_lcd_t      g_lcd;
static board_sensors_t g_sens;
static bool            g_deg_f = (DEFAULT_DEG_F != 0);
static bool            g_charging_standby = false;
static uint8_t         g_bl_idx = 0u;
static const uint8_t   k_bl_levels[4] = { 10u, 5u, 2u, 0u }; /* 100%, 50%, 20%, OFF */
static uint8_t         g_co2_level = 0u;       /* 0=Green, 1=Yellow, 2=Orange, 3=Red */
static bool            g_co2_level_valid = false;

/* Update CO2 severity level with CO2_HYSTERESIS_PPM to avoid boundary chatter */
static uint8_t update_co2_level(uint8_t cur_level, uint16_t ppm) {
    while (cur_level < 3u) {
        uint16_t up_th = (cur_level == 0u) ? CO2_THRESH_YELLOW
                       : (cur_level == 1u) ? CO2_THRESH_ORANGE
                                           : CO2_THRESH_RED;
        if (ppm >= up_th) {
            cur_level++;
        } else {
            break;
        }
    }
    while (cur_level > 0u) {
        uint16_t up_th = (cur_level == 1u) ? CO2_THRESH_YELLOW
                       : (cur_level == 2u) ? CO2_THRESH_ORANGE
                                           : CO2_THRESH_RED;
        uint16_t dn_th = (up_th > CO2_HYSTERESIS_PPM) ? (uint16_t)(up_th - CO2_HYSTERESIS_PPM) : 0u;
        if (ppm < dn_th) {
            cur_level--;
        } else {
            break;
        }
    }
    return cur_level;
}

static void power_latch_set(bool on) {
    if (on) GPIOA->BSRR = (1u << 5);
    else    GPIOA->BRR  = (1u << 5);
}

static void run_mhz19b_zero_calibration(void) {
    buzzer_stop_alarms();

    /* Ensure backlight is visible during calibration prompt */
    if (g_bl_duty == 0u) {
        g_bl_duty = 5u;
    }

    /* Rising chime confirms entering 5-click zero-calibration countdown */
    buzzer_play_cal_start();
    delay_ms_feed(200u);

    /* Cancellable countdown (C-03 -> C-02 -> C-01); tap button to cancel */
    for (uint8_t sec = MHZ19_ZERO_CAL_COUNTDOWN; sec > 0u; sec--) {
        char buf[5] = { 'C', '-', '0', (char)('0' + (sec % 10u)), '\0' };
        mt05_lcd_clear(&g_lcd);
        mt05_lcd_set_static_labels(&g_lcd, true);
        mt05_lcd_set_string(&g_lcd, 0u, buf);
        mt05_lcd_set_string(&g_lcd, 8u, "CAL ");
        mt05_lcd_set_bar(&g_lcd, (mt05_bar_t)(sec % 4u));
        mt05_lcd_flush(&g_lcd);

        uint32_t t0 = g_ms;
        while ((uint32_t)(g_ms - t0) < 1000u) {
            iwdg_feed();
            /* Any new button press during countdown cancels safely */
            if ((GPIOB->IDR & (1u << 7)) == 0u) {
                s_btn.wait_initial_release = true;
                s_btn.click_cnt = 0u;
                buzzer_play_cal_cancel();
                mt05_lcd_clear(&g_lcd);
                mt05_lcd_set_static_labels(&g_lcd, true);
                mt05_lcd_set_string(&g_lcd, 0u, "----");
                mt05_lcd_flush(&g_lcd);
                delay_ms_feed(500u);
                g_bl_duty = k_bl_levels[g_bl_idx];
                return;
            }
        }
    }

    /* Execute MH-Z19B 400 ppm zero-point calibration command (0x87) */
    mhz19b_zero_calibrate();
    buzzer_play_cal_done();

    mt05_lcd_clear(&g_lcd);
    mt05_lcd_set_static_labels(&g_lcd, true);
    mt05_lcd_set_string(&g_lcd, 0u, "CAL ");
    mt05_lcd_set_string(&g_lcd, 8u, "donE");
    mt05_lcd_set_bar(&g_lcd, MT05_BAR_GREEN);
    mt05_lcd_flush(&g_lcd);
    delay_ms_feed(1500u);

    /* Immediately request fresh reading after calibration and re-evaluate level */
    g_co2_level = 0u;
    g_co2_level_valid = false;
    mhz19b_request_read();
    g_bl_duty = k_bl_levels[g_bl_idx];
}

static void enter_power_off(void) {
    buzzer_stop_alarms();
    g_co2_level = 0u;
    g_co2_level_valid = false;
    buzzer_play_poweroff();
    delay_ms_feed(210u);

    if ((GPIOC->IDR & (1u << 1)) != 0u) {
        /* USB is plugged in -> switch to clean charging-only standby screen */
        g_charging_standby = true;
        g_bl_duty = 2u;
        mt05_lcd_clear(&g_lcd);
        mt05_lcd_flush(&g_lcd);
    } else {
        /* Battery only -> turn off display and release PA5 power latch */
        g_bl_duty = 0u;
        mt05_lcd_clear(&g_lcd);
        mt05_lcd_flush(&g_lcd);
        mt05_lcd_set_power(&g_lcd, false);
        power_latch_set(false);
        while (1) {
            iwdg_feed();
        }
    }
}

int main(void) {
    /* 1. Enable GPIO clocks and latch main power (PA5) immediately */
    RCC->IOPENR |= RCC_IOPENR_GPIOAEN | RCC_IOPENR_GPIOBEN | RCC_IOPENR_GPIOCEN;
    gpio_config(GPIOA, 5u, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, 0u);
    gpio_config(GPIOB, 7u, GPIO_MODE_INPUT,  GPIO_PUPD_UP,   0u);
    gpio_config(GPIOC, 1u, GPIO_MODE_INPUT,  GPIO_PUPD_NONE, 0u);
    power_latch_set(true);

    /* Ignore initial held power button until user releases it */
    s_btn.wait_initial_release = ((GPIOB->IDR & (1u << 7)) == 0u);

    /* 2. Configure 1 ms SysTick (24 MHz / 1000 - 1 = 23999) */
    SysTick->LOAD = 23999u;
    SysTick->VAL  = 0u;
    SysTick->CTRL = 0x07u; /* CLKSOURCE | TICKINT | ENABLE */

    /* 3. Start 4-second Independent Watchdog */
    iwdg_init_4s();

    /* 4. Configure LCD pins (PA0=DATA, PB0=WR, PB1=CS) & Backlight (PB2) */
    gpio_config(GPIOA, 0u, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, 0u);
    gpio_config(GPIOB, 0u, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, 0u);
    gpio_config(GPIOB, 1u, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, 0u);
    gpio_config(GPIOB, 2u, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, 0u);
    GPIOB->BRR = (1u << 2);

    /* 5. Initialize peripherals */
    buzzer_init();
    sensors_init();
    tim14_init_500us();
    mhz19b_init();

    mt05_lcd_io_t lcd_io = {
        .cs_write   = lcd_cs_write,
        .wr_write   = lcd_wr_write,
        .data_write = lcd_data_write,
        .delay_us   = delay_us
    };
    mt05_lcd_init(&g_lcd, &lcd_io);

    /* Turn on backlight and run boot LCD marquee animation while MH-Z19B warms up */
    g_bl_idx  = 0u;
    g_bl_duty = k_bl_levels[g_bl_idx];

    /* Send ABC setting & first CO2 query right before animation so reading is ready immediately */
    mhz19b_set_abc(MHZ19_ENABLE_ABC_ON_BOOT != 0);
    delay_ms_feed(30u);
    mhz19b_request_read();

#if BOOT_SOUND_ENABLED
    buzzer_play_boot_melody();
#else
    buzzer_beep(70u);
#endif
    lcd_run_boot_marquee(&g_lcd, delay_ms_feed);

    /* Prime sensors once before entering main loop */
    sensors_update(&g_sens);

    uint32_t last_mhz_poll_ms  = g_ms;
    uint32_t last_sensor_ms    = g_ms;
    uint32_t last_lcd_ms       = g_ms;
    uint8_t  charge_anim_step  = 0u;
    uint8_t  low_bat_count     = 0u;
    bool     force_lcd_refresh = false;

    while (1) {
        iwdg_feed();
        uint32_t now = g_ms;

        /* Button handling */
        btn_event_t ev = button_poll(now);
        if (g_charging_standby) {
            if (ev != BTN_EV_NONE) {
                /* Wake back up from charging standby */
                g_charging_standby = false;
                g_bl_idx  = 0u;
                g_bl_duty = k_bl_levels[g_bl_idx];
                mt05_lcd_set_power(&g_lcd, true);
                mhz19b_request_read();
#if BOOT_SOUND_ENABLED
                buzzer_play_boot_melody();
#endif
                lcd_run_boot_marquee(&g_lcd, delay_ms_feed);
                force_lcd_refresh = true;
            } else if ((GPIOC->IDR & (1u << 1)) == 0u) {
                /* USB unplugged while in charging standby -> cut power */
                power_latch_set(false);
                while (1) { iwdg_feed(); }
            }
        } else {
            switch (ev) {
                case BTN_EV_CLICK_1:
                    g_deg_f = !g_deg_f;
                    force_lcd_refresh = true;
                    break;
                case BTN_EV_CLICK_2: {
                    bool next_en = !buzzer_is_alarm_enabled();
                    buzzer_set_alarm_enabled(next_en);
                    /* Rising 2-tone = ON, falling 2-tone = OFF */
                    buzzer_play_alarm_toggle(next_en);
                    force_lcd_refresh = true;
                    break;
                }
                case BTN_EV_CLICK_3:
                    g_bl_idx = (uint8_t)((g_bl_idx + 1u) & 3u);
                    g_bl_duty = k_bl_levels[g_bl_idx];
                    break;
                case BTN_EV_CLICK_5:
                    run_mhz19b_zero_calibration();
                    last_mhz_poll_ms = g_ms;
                    force_lcd_refresh = true;
                    break;
                case BTN_EV_LONG:
                    enter_power_off();
                    break;
                default:
                    break;
            }
        }

        /* Poll MH-Z19B once every MHZ19_POLL_INTERVAL_MS (1 s) */
        if (!g_charging_standby && (uint32_t)(now - last_mhz_poll_ms) >= MHZ19_POLL_INTERVAL_MS) {
            last_mhz_poll_ms = now;
            mhz19b_request_read();
        }

        /* Update onboard sensors every 250 ms */
        if ((uint32_t)(now - last_sensor_ms) >= 250u) {
            last_sensor_ms = now;
            sensors_update(&g_sens);

            /* Low battery protection when running on battery only */
            if (!g_sens.usb_plugged && g_sens.vbat_mv < VBAT_SHUTDOWN_MV) {
                if (++low_bat_count >= 12u) { /* 3 seconds continuously below 3.15V */
                    enter_power_off();
                }
            } else {
                low_bat_count = 0u;
            }
        }

        /* Update LCD every 100 ms (or 400 ms in charging standby) */
        uint32_t lcd_period = g_charging_standby ? 400u : 100u;
        if (force_lcd_refresh || (uint32_t)(now - last_lcd_ms) >= lcd_period) {
            force_lcd_refresh = false;
            last_lcd_ms = now;
            mt05_lcd_clear(&g_lcd);

            if (g_charging_standby) {
                charge_anim_step = (uint8_t)((charge_anim_step + 1u) & 3u);
                mt05_lcd_set_battery(&g_lcd, charge_anim_step);
                mt05_lcd_flush(&g_lcd);
                continue;
            }

            /* Normal monitoring screen */
            mt05_lcd_set_static_labels(&g_lcd, true);
            mt05_lcd_set_speaker(&g_lcd, buzzer_is_alarm_enabled());

            /* Battery icon (animates climb while USB plugged in) */
            if (g_sens.usb_plugged) {
                static uint8_t chg_div = 0u;
                if (++chg_div >= 4u) {
                    chg_div = 0u;
                    charge_anim_step++;
                    if (charge_anim_step > 3u) {
                        charge_anim_step = g_sens.batt_level;
                    }
                }
                mt05_lcd_set_battery(&g_lcd, charge_anim_step);
            } else {
                mt05_lcd_set_battery(&g_lcd, g_sens.batt_level);
            }

            /* Real CO2 from MH-Z19B + Plan 1 thresholds with 50 ppm hysteresis */
            if (mhz19b_is_fresh(now, MHZ19_TIMEOUT_MS)) {
                mhz19b_data_t co2;
                mhz19b_get_data(&co2);
                mt05_lcd_set_co2(&g_lcd, co2.co2_ppm);

                uint8_t prev_level = g_co2_level_valid ? g_co2_level : 0u;
                g_co2_level = update_co2_level(prev_level, co2.co2_ppm);
                g_co2_level_valid = true;

                if (g_co2_level == 0u) {
                    mt05_lcd_set_bar(&g_lcd, MT05_BAR_GREEN);
                    buzzer_stop_alarms();
                } else if (g_co2_level == 1u) {
                    mt05_lcd_set_bar(&g_lcd, MT05_BAR_YELLOW);
                    buzzer_stop_alarms();
                } else if (g_co2_level == 2u) {
                    mt05_lcd_set_bar(&g_lcd, MT05_BAR_ORANGE);
                    buzzer_set_alarm(BUZZER_ALARM_OFF);
                    if (prev_level < 2u) {
                        /* Rising into Orange: warm one-shot 2-tone reminder (if alarm enabled) */
                        buzzer_trigger_orange_alert();
                    }
                } else {
                    mt05_lcd_set_bar(&g_lcd, MT05_BAR_RED);
                    buzzer_set_alarm(BUZZER_ALARM_SLOW);
                }
            } else {
                g_co2_level = 0u;
                g_co2_level_valid = false;
                mt05_lcd_set_string(&g_lcd, 0u, "----");
                mt05_lcd_set_bar(&g_lcd, MT05_BAR_GREEN);
                buzzer_stop_alarms();
            }

            /* Onboard HCHO / TVOC / Temp / Humi */
            mt05_lcd_set_hcho(&g_lcd, g_sens.hcho_milli);
            mt05_lcd_set_tvoc(&g_lcd, g_sens.tvoc_milli);

            float t_disp = g_deg_f ? (g_sens.temp_c * 1.8f + 32.0f) : g_sens.temp_c;
            int16_t t_int = (int16_t)(t_disp >= 0.0f ? (t_disp + 0.5f) : (t_disp - 0.5f));
            mt05_lcd_set_temp(&g_lcd, t_int, g_deg_f);
            mt05_lcd_set_humi(&g_lcd, g_sens.humi_rh);

            mt05_lcd_flush(&g_lcd);
        }
    }
}
