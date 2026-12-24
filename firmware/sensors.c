#include "sensors.h"
#include "config.h"
#include "py32f002b_reg.h"
#include "sensor_tables.h"

#define AVG_N 8u

static volatile uint16_t s_adc_vbat[AVG_N];
static volatile uint16_t s_adc_ntc[AVG_N];
static volatile uint16_t s_adc_voc[AVG_N];
static volatile uint16_t s_adc_hr[AVG_N];
static volatile uint16_t s_adc_vref = 1500u;

static volatile uint8_t  s_idx_vbat = 0;
static volatile uint8_t  s_idx_ntc  = 0;
static volatile uint8_t  s_idx_voc  = 0;
static volatile uint8_t  s_idx_hr   = 0;
static volatile uint8_t  s_phase    = 0; /* 0..3: 500us x 4 = 2ms (500Hz/1kHz AC) */
static volatile uint8_t  s_rr_ch    = 0; /* round-robin 0..3 for vbat/ntc/voc/vref */

/* Smooth auto-baseline for onboard MEMS VOC sensor (SENSOR2 on PC0) */
static float s_voc_base = 0.0f;
static float s_voc_filt = 0.0f;

static uint16_t adc_read_channel(uint8_t ch) {
    /* Stop/disable if enabled before changing CHSELR (PY32F002B safe pattern) */
    if (ADC1->CR & ADC_CR_ADEN) {
        ADC1->CR |= ADC_CR_ADDIS;
        uint32_t g = 2000u;
        while ((ADC1->CR & ADC_CR_ADEN) && g--) { }
    }

    ADC1->CHSELR = (1u << ch);
    ADC1->ISR    = 0xFFu;
    ADC1->CR     = ADC_CR_ADEN;
    for (volatile int d = 0; d < 24; d++) { }

    ADC1->CR |= ADC_CR_ADSTART;
    uint32_t guard = 20000u;
    while (((ADC1->ISR & ADC_ISR_EOC) == 0u) && guard--) { }
    uint16_t val = (uint16_t)(ADC1->DR & 0x0FFFu);

    ADC1->CR |= ADC_CR_ADDIS;
    guard = 2000u;
    while ((ADC1->CR & ADC_CR_ADEN) && guard--) { }
    return val;
}

static uint16_t avg_u16(const volatile uint16_t *arr) {
    uint32_t sum = 0;
    for (uint8_t i = 0; i < AVG_N; i++) {
        sum += arr[i];
    }
    return (uint16_t)(sum / AVG_N);
}

void sensors_init(void) {
    RCC->IOPENR  |= RCC_IOPENR_GPIOAEN | RCC_IOPENR_GPIOBEN | RCC_IOPENR_GPIOCEN;
    RCC->APBENR2 |= RCC_APBENR2_ADCEN;

    /* Analog inputs: PA3 (ADC1 NTC), PA4 (ADC2 HR202), PA6 (ADC3 VBAT/2), PC0 (ADC5 SENSOR2) */
    gpio_config(GPIOA, 3u, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, 0u);
    gpio_config(GPIOA, 4u, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, 0u);
    gpio_config(GPIOA, 6u, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, 0u);
    gpio_config(GPIOC, 0u, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, 0u);

    /* HR202 AC drive outputs: PA1, PB3 */
    gpio_config(GPIOA, 1u, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, 0u);
    gpio_config(GPIOB, 3u, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, 0u);
    GPIOA->BRR = (1u << 1);
    GPIOB->BRR = (1u << 3);

    /* USB 5V detect input: PC1 */
    gpio_config(GPIOC, 1u, GPIO_MODE_INPUT, GPIO_PUPD_NONE, 0u);

    /* Configure ADC1 (matches stock live registers: PCLK/8, 239.5 cycles, VREFINT enabled) */
    ADC1->CR    = 0u;
    ADC1->CFGR1 = 0x00001000u;
    ADC1->CFGR2 = 0x20000000u;
    ADC1->SMPR  = 0x00000007u;
    ADC1_CCR   |= ADC_CCR_VREFEN;

    /* Run internal ADC self-calibration */
    ADC1->CR |= ADC_CR_ADCAL;
    uint32_t guard = 50000u;
    while ((ADC1->CR & ADC_CR_ADCAL) && guard--) { }

    /* Prime all moving-average buffers with initial readings */
    uint16_t v_bat  = adc_read_channel(3u);
    uint16_t v_ntc  = adc_read_channel(1u);
    uint16_t v_voc  = adc_read_channel(5u);
    uint16_t v_vref = adc_read_channel(9u);
    if (v_vref > 100u) {
        s_adc_vref = v_vref;
    }
    for (uint8_t i = 0; i < AVG_N; i++) {
        s_adc_vbat[i] = v_bat;
        s_adc_ntc[i]  = v_ntc;
        s_adc_voc[i]  = v_voc;
        s_adc_hr[i]   = 2048u;
    }
    s_voc_base = (float)v_voc;
    s_voc_filt = (float)v_voc;
}

void sensors_tim14_isr_500us(void) {
    /* Exact stock HR202 1 kHz AC excitation & ADC schedule (sub_0800433C) */
    if (s_phase < 2u) {
        GPIOB->BSRR = (1u << 3); /* PB3 = HIGH */
        GPIOA->BRR  = (1u << 1); /* PA1 = LOW  */
        if (s_phase == 1u) {
            s_adc_hr[s_idx_hr] = adc_read_channel(2u);
            s_idx_hr = (uint8_t)((s_idx_hr + 1u) % AVG_N);
        }
    } else {
        GPIOB->BRR  = (1u << 3); /* PB3 = LOW  */
        GPIOA->BSRR = (1u << 1); /* PA1 = HIGH */
    }

    s_phase++;
    if (s_phase >= 4u) {
        s_phase = 0u;
        /* Sample one auxiliary channel every 2 ms */
        switch (s_rr_ch) {
            case 0u:
                s_adc_vbat[s_idx_vbat] = adc_read_channel(3u);
                s_idx_vbat = (uint8_t)((s_idx_vbat + 1u) % AVG_N);
                break;
            case 1u:
                s_adc_ntc[s_idx_ntc] = adc_read_channel(1u);
                s_idx_ntc = (uint8_t)((s_idx_ntc + 1u) % AVG_N);
                break;
            case 2u:
                s_adc_voc[s_idx_voc] = adc_read_channel(5u);
                s_idx_voc = (uint8_t)((s_idx_voc + 1u) % AVG_N);
                break;
            default: {
                uint16_t vr = adc_read_channel(9u);
                if (vr > 100u) {
                    s_adc_vref = vr;
                }
                break;
            }
        }
        s_rr_ch = (uint8_t)((s_rr_ch + 1u) & 3u);
    }
}

static float calc_ntc_temp_c(uint16_t adc) {
    if (adc < 20u)   return 95.0f;
    if (adc > 4070u) return -10.0f;
    float r_kohm = ((float)adc * 100.0f) / (4096.0f - (float)adc);

    if (r_kohm >= k_ntc_r_kohm[0])  return -10.0f;
    if (r_kohm <= k_ntc_r_kohm[21]) return 95.0f;

    for (int i = 0; i < 21; i++) {
        if (r_kohm <= k_ntc_r_kohm[i] && r_kohm >= k_ntc_r_kohm[i + 1]) {
            float frac = (k_ntc_r_kohm[i] - r_kohm) / (k_ntc_r_kohm[i] - k_ntc_r_kohm[i + 1]);
            return (-10.0f + (float)(i * 5)) + frac * 5.0f;
        }
    }
    return 25.0f;
}

static uint8_t calc_hr202_rh(uint16_t adc, float temp_c) {
    if (adc < 20u)   return 90u;
    if (adc > 4070u) return 10u;

    /* Matches stock sub_08000D7C + sub_08002200 */
    float r_kohm = ((float)adc * 5.0f) / (4096.0f - (float)adc);

    float t = temp_c;
    if (t < 5.0f)  t = 5.0f;
    if (t > 60.0f) t = 60.0f;

    int col = (int)((t - 5.0f) / 5.0f);
    if (col > 10) col = 10;
    float t_frac = (t - (5.0f + (float)(col * 5))) / 5.0f;

    /* Interpolate column resistances at exact temperature t */
    float r_top = k_hr202_r_kohm[0][col] + (k_hr202_r_kohm[0][col + 1] - k_hr202_r_kohm[0][col]) * t_frac;
    if (r_kohm >= r_top) return 10u;

    float r_bot = k_hr202_r_kohm[16][col] + (k_hr202_r_kohm[16][col + 1] - k_hr202_r_kohm[16][col]) * t_frac;
    if (r_kohm <= r_bot) return 90u;

    for (int row = 0; row < 16; row++) {
        float r0 = k_hr202_r_kohm[row][col]     + (k_hr202_r_kohm[row][col + 1]     - k_hr202_r_kohm[row][col])     * t_frac;
        float r1 = k_hr202_r_kohm[row + 1][col] + (k_hr202_r_kohm[row + 1][col + 1] - k_hr202_r_kohm[row + 1][col]) * t_frac;
        if (r_kohm <= r0 && r_kohm >= r1) {
            float rh_frac = (r0 - r_kohm) / (r0 - r1);
            int rh = (int)(10.0f + (float)(row * 5) + rh_frac * 5.0f + 0.5f);
            if (rh < 10) rh = 10;
            if (rh > 99) rh = 99;
            return (uint8_t)rh;
        }
    }
    return 50u;
}

void sensors_update(board_sensors_t *out) {
    uint16_t adc_vbat = avg_u16(s_adc_vbat);
    uint16_t adc_ntc  = avg_u16(s_adc_ntc);
    uint16_t adc_voc  = avg_u16(s_adc_voc);
    uint16_t adc_hr   = avg_u16(s_adc_hr);
    uint16_t adc_vref = s_adc_vref;

    /* 1. Temperature & Humidity */
    float temp_c = calc_ntc_temp_c(adc_ntc) + TEMP_OFFSET_C;
    out->temp_c  = temp_c;
    out->humi_rh = calc_hr202_rh(adc_hr, temp_c);

    /* 2. Battery voltage (VBAT/2 vs 1.2V VREFINT -> mV = adc_vbat * 2400 / adc_vref) */
    uint32_t vbat_mv = (adc_vref > 100u) ? ((uint32_t)adc_vbat * 2400u) / adc_vref : 3700u;
    out->vbat_mv = (uint16_t)vbat_mv;
    out->usb_plugged = ((GPIOC->IDR & (1u << 1)) != 0u);

    if (vbat_mv >= 3950u)      out->batt_level = 3u;
    else if (vbat_mv >= 3720u) out->batt_level = 2u;
    else if (vbat_mv >= 3500u) out->batt_level = 1u;
    else                       out->batt_level = 0u;

    /* 3. Onboard MEMS VOC relative index (SENSOR2 -> HCHO & TVOC rows, does NOT drive CO2 or alarms) */
    s_voc_filt = s_voc_filt * 0.85f + (float)adc_voc * 0.15f;
    if (s_voc_filt < s_voc_base) {
        /* Track cleaner air downward quickly */
        s_voc_base = s_voc_base * 0.95f + s_voc_filt * 0.05f;
    } else {
        /* Very slow upward drift compensation */
        s_voc_base = s_voc_base * 0.9995f + s_voc_filt * 0.0005f;
    }
    float delta = s_voc_filt - s_voc_base;
    if (delta < 0.0f) delta = 0.0f;
    /* Scale delta gently to 0.000 .. 1.999 mg/m3 TVOC and ~0.2x HCHO */
    uint32_t tvoc = (uint32_t)(delta * 1.5f);
    if (tvoc > 1999u) tvoc = 1999u;
    uint32_t hcho = tvoc / 5u;
    if (hcho > 9999u) hcho = 9999u;
    out->tvoc_milli = (uint16_t)tvoc;
    out->hcho_milli = (uint16_t)hcho;
}
