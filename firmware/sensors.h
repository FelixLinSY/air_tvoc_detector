#ifndef SENSORS_H
#define SENSORS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    float    temp_c;
    uint8_t  humi_rh;
    uint16_t tvoc_milli;  /* 0.001 mg/m3 units (from onboard SENSOR2) */
    uint16_t hcho_milli;  /* 0.001 mg/m3 units (from onboard SENSOR2) */
    uint16_t vbat_mv;
    uint8_t  batt_level;  /* 0..3 */
    bool     usb_plugged;
} board_sensors_t;

void sensors_init(void);

/* Call from TIM14_IRQHandler every 500 us: drives HR202 AC square wave & samples all ADC channels */
void sensors_tim14_isr_500us(void);

/* Call once per ~250-1000 ms in main loop to compute calibrated readings */
void sensors_update(board_sensors_t *out);

#endif /* SENSORS_H */
