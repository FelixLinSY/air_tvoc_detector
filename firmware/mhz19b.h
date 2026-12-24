#ifndef MHZ19B_H
#define MHZ19B_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t co2_ppm;
    int8_t   temp_c;
    uint8_t  status;
    uint32_t last_valid_ms;
    uint32_t rx_frames;
    bool     has_valid;
} mhz19b_data_t;

void mhz19b_init(void);
void mhz19b_request_read(void);
void mhz19b_set_abc(bool enable);
void mhz19b_zero_calibrate(void);
void mhz19b_get_data(mhz19b_data_t *out);
bool mhz19b_is_fresh(uint32_t now_ms, uint32_t timeout_ms);

/* Called from USART1_IRQHandler */
void mhz19b_irq_handler(uint32_t now_ms);

#endif /* MHZ19B_H */
