#include "mhz19b.h"
#include "config.h"
#include "py32f002b_reg.h"

static volatile uint8_t  s_rx_buf[9];
static volatile uint8_t  s_rx_idx = 0;
static volatile uint16_t s_co2_ppm = 0;
static volatile int8_t   s_temp_c = 25;
static volatile uint8_t  s_status = 0;
static volatile uint32_t s_last_valid_ms = 0;
static volatile uint32_t s_rx_frames = 0;
static volatile bool     s_has_valid = false;

static uint8_t calc_checksum(const volatile uint8_t *pkt) {
    uint8_t sum = 0;
    for (int i = 1; i <= 7; i++) {
        sum = (uint8_t)(sum + pkt[i]);
    }
    return (uint8_t)(0xFFu - sum + 1u);
}

static void uart1_send_bytes(const uint8_t *data, uint8_t len) {
    for (uint8_t i = 0; i < len; i++) {
        uint32_t guard = 50000u;
        while (((USART1->SR & USART_SR_TXE) == 0u) && guard--) { }
        USART1->DR = data[i];
    }
    uint32_t guard = 50000u;
    while (((USART1->SR & USART_SR_TC) == 0u) && guard--) { }
}

void mhz19b_init(void) {
    RCC->IOPENR  |= RCC_IOPENR_GPIOBEN;
    RCC->APBENR2 |= RCC_APBENR2_USART1EN;

    /* PB4 = USART1_TX (AF1 -> J3 CO2-RX -> MH-Z19B Rx)
     * PB5 = USART1_RX (AF1 -> J3 CO2-TX -> MH-Z19B Tx) */
    gpio_config(GPIOB, 4u, GPIO_MODE_AF, GPIO_PUPD_UP, 1u);
    gpio_config(GPIOB, 5u, GPIO_MODE_AF, GPIO_PUPD_UP, 1u);

    USART1->CR1 = 0u;
    USART1->CR2 = 0u;
    USART1->CR3 = 0u;
    USART1->BRR = (uint32_t)(24000000u / MHZ19_BAUDRATE); /* 2500 for 9600 bps */
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE;

    /* Flush any stale RX byte */
    while (USART1->SR & USART_SR_RXNE) {
        (void)USART1->DR;
    }

    s_rx_idx = 0;
    nvic_enable_irq(USART1_IRQn);
}

void mhz19b_request_read(void) {
    static const uint8_t cmd[9] = { 0xFF, 0x01, 0x86, 0x00, 0x00, 0x00, 0x00, 0x00, 0x79 };
    s_rx_idx = 0;
    uart1_send_bytes(cmd, 9u);
}

void mhz19b_set_abc(bool enable) {
    uint8_t cmd[9] = { 0xFF, 0x01, 0x79, enable ? 0xA0u : 0x00u, 0x00, 0x00, 0x00, 0x00, 0x00 };
    cmd[8] = calc_checksum(cmd);
    uart1_send_bytes(cmd, 9u);
}

void mhz19b_zero_calibrate(void) {
    static const uint8_t cmd[9] = { 0xFF, 0x01, 0x87, 0x00, 0x00, 0x00, 0x00, 0x00, 0x78 };
    uart1_send_bytes(cmd, 9u);
}

void mhz19b_irq_handler(uint32_t now_ms) {
    uint32_t sr = USART1->SR;
    if (sr & (USART_SR_RXNE | 0x0Fu)) {
        uint8_t b = (uint8_t)(USART1->DR & 0xFFu);
        if ((sr & USART_SR_RXNE) == 0u) {
            return;
        }

        if (s_rx_idx == 0u) {
            if (b == 0xFFu) {
                s_rx_buf[0] = b;
                s_rx_idx = 1u;
            }
            return;
        }
        if (s_rx_idx == 1u) {
            if (b == 0x86u) {
                s_rx_buf[1] = b;
                s_rx_idx = 2u;
            } else {
                s_rx_idx = (b == 0xFFu) ? 1u : 0u;
            }
            return;
        }

        s_rx_buf[s_rx_idx++] = b;
        if (s_rx_idx >= 9u) {
            s_rx_idx = 0u;
            if (s_rx_buf[8] == calc_checksum(s_rx_buf)) {
                uint16_t ppm = (uint16_t)(((uint16_t)s_rx_buf[2] << 8) | s_rx_buf[3]);
                if (ppm > 9999u) {
                    ppm = 9999u;
                }
                s_co2_ppm       = ppm;
                s_temp_c        = (int8_t)((int)s_rx_buf[4] - 40);
                s_status        = s_rx_buf[5];
                s_last_valid_ms = now_ms;
                s_rx_frames++;
                s_has_valid     = true;
            }
        }
    }
}

void mhz19b_get_data(mhz19b_data_t *out) {
    __disable_irq();
    out->co2_ppm       = s_co2_ppm;
    out->temp_c        = s_temp_c;
    out->status        = s_status;
    out->last_valid_ms = s_last_valid_ms;
    out->rx_frames     = s_rx_frames;
    out->has_valid     = s_has_valid;
    __enable_irq();
}

bool mhz19b_is_fresh(uint32_t now_ms, uint32_t timeout_ms) {
    if (!s_has_valid) {
        return false;
    }
    return (uint32_t)(now_ms - s_last_valid_ms) < timeout_ms;
}
