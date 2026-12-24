#include "mt05_lcd.h"
#include <string.h>

/* HT1621 / TM1621 / VK1621 command codes (sent as 3-bit mode 0b100 + 9-bit cmd<<1) */
#define HT1621_CMD_SYS_EN    0x01u
#define HT1621_CMD_LCD_OFF   0x02u
#define HT1621_CMD_LCD_ON    0x03u
#define HT1621_CMD_TIMER_DIS 0x04u
#define HT1621_CMD_WDT_DIS   0x05u
#define HT1621_CMD_BIAS_1_3  0x29u /* 1/3 bias, 4 commons */

/* Standard 7-segment font from stock firmware (0x08004A10): bit0=A .. bit6=G */
static const uint8_t k_font_digits[10] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
};

static const uint8_t k_font_upper[26] = {
    0x77, 0x40, 0x39, 0x3F, 0x79, 0x71, 0x40, 0x76, 0x06, 0x40,
    0x40, 0x38, 0x40, 0x37, 0x3F, 0x73, 0x40, 0x50, 0x6D, 0x78,
    0x3E, 0x3E, 0x40, 0x76, 0x40, 0x40
};

static const uint8_t k_font_lower[26] = {
    0x77, 0x7C, 0x58, 0x5E, 0x79, 0x71, 0x40, 0x40, 0x40, 0x40,
    0x40, 0x38, 0x40, 0x54, 0x5C, 0x73, 0x67, 0x50, 0x40, 0x78,
    0x3E, 0x3E, 0x40, 0x40, 0x40, 0x40
};

/*
 * Exact 138-entry segment mapping table extracted from stock firmware (0x080048FC).
 * Each entry is { raw_byte_index (0..15), bit_index (0..7) }.
 *   Entries   0..118: Digits 0..16, 7 segments each (A, B, C, D, E, F, G)
 *   Entries 119..137: Icons 119..137 (0x77..0x89)
 */
static const uint8_t k_seg_map[138][2] = {
    /* Digit 0: CO2 thousands */
    { 0, 0}, { 0, 1}, { 0, 2}, { 0, 3}, { 0, 7}, { 0, 5}, { 0, 6},
    /* Digit 1: CO2 hundreds */
    { 1, 0}, { 1, 1}, { 1, 2}, { 1, 3}, { 1, 7}, { 1, 5}, { 1, 6},
    /* Digit 2: CO2 tens */
    { 2, 0}, { 2, 1}, { 2, 2}, { 2, 3}, { 2, 7}, { 2, 5}, { 2, 6},
    /* Digit 3: CO2 ones */
    { 3, 0}, { 3, 1}, { 3, 2}, { 3, 3}, { 3, 7}, { 3, 5}, { 3, 6},
    /* Digit 4: TVOC integer digit (2 physical segments: B13.b7 + B14.b7 -> '0'/'1'/blank) */
    {13, 7}, {14, 7}, {14, 7}, {13, 7}, {13, 7}, {13, 7}, {13, 7},
    /* Digit 5: TVOC 0.X */
    {14, 0}, {14, 1}, {14, 2}, {14, 3}, {15, 6}, {15, 4}, {15, 5},
    /* Digit 6: TVOC 0.0X */
    {13, 0}, {13, 1}, {13, 2}, {13, 3}, {14, 6}, {14, 4}, {14, 5},
    /* Digit 7: TVOC 0.00X */
    {12, 0}, {12, 1}, {12, 2}, {12, 3}, {13, 6}, {13, 4}, {13, 5},
    /* Digit 8: HCHO integer digit */
    {12, 4}, {12, 5}, {12, 6}, {12, 7}, { 4, 6}, { 4, 4}, { 4, 5},
    /* Digit 9: HCHO 0.X */
    {11, 4}, {11, 5}, {11, 6}, {11, 7}, {11, 2}, {11, 0}, {11, 1},
    /* Digit 10: HCHO 0.0X */
    {10, 4}, {10, 5}, {10, 6}, {10, 7}, {10, 2}, {10, 0}, {10, 1},
    /* Digit 11: HCHO 0.00X */
    { 9, 4}, { 9, 5}, { 9, 6}, { 9, 7}, { 9, 2}, { 9, 0}, { 9, 1},
    /* Digit 12: TEMP hundreds ('1' only, single physical segment B05.b7) */
    { 5, 7}, { 5, 7}, { 5, 7}, { 5, 7}, { 5, 7}, { 5, 7}, { 5, 7},
    /* Digit 13: TEMP tens */
    { 5, 3}, { 5, 2}, { 5, 1}, { 5, 0}, { 5, 4}, { 5, 6}, { 5, 5},
    /* Digit 14: TEMP ones */
    { 6, 3}, { 6, 2}, { 6, 1}, { 6, 0}, { 6, 4}, { 6, 6}, { 6, 5},
    /* Digit 15: HUMI tens */
    { 7, 3}, { 7, 2}, { 7, 1}, { 7, 0}, { 7, 4}, { 7, 6}, { 7, 5},
    /* Digit 16: HUMI ones */
    { 8, 3}, { 8, 2}, { 8, 1}, { 8, 0}, { 8, 4}, { 8, 6}, { 8, 5},
    /* Icons 119..137 */
    { 0, 4}, /* 119 (0x77): unused / cleared in test */
    {15, 0}, /* 120 (0x78): Battery outline */
    {15, 2}, /* 121 (0x79): Battery bar 1 */
    {15, 3}, /* 122 (0x7A): Battery bar 2 */
    {15, 1}, /* 123 (0x7B): Battery bar 3 */
    { 3, 4}, /* 124 (0x7C): Speaker / alarm icon */
    { 1, 4}, /* 125 (0x7D): Static label group 1 */
    { 4, 7}, /* 126 (0x7E): Static label group 2 */
    {10, 3}, /* 127 (0x7F): Static label group 3 */
    { 9, 3}, /* 128 (0x80): Static label group 4 */
    {15, 7}, /* 129 (0x81): Static label group 5 */
    {11, 3}, /* 130 (0x82): Static label group 6 */
    { 6, 7}, /* 131 (0x83): Static label group 7 */
    { 7, 7}, /* 132 (0x84): °C */
    { 8, 7}, /* 133 (0x85): °F */
    { 4, 3}, /* 134 (0x86): Color bar arrow - Green */
    { 4, 2}, /* 135 (0x87): Color bar arrow - Yellow */
    { 4, 1}, /* 136 (0x88): Color bar arrow - Orange */
    { 4, 0}  /* 137 (0x89): Color bar arrow - Red */
};

static void ht1621_write_bits_msb(const mt05_lcd_io_t *io, uint8_t data, uint8_t count) {
    for (uint8_t i = 0; i < count; i++) {
        io->data_write((data & 0x80u) != 0);
        io->delay_us(2);
        io->wr_write(true);
        io->delay_us(2);
        data <<= 1;
        io->wr_write(false);
    }
}

static void ht1621_send_cmd(const mt05_lcd_io_t *io, uint8_t cmd) {
    io->cs_write(false);
    io->delay_us(2);
    ht1621_write_bits_msb(io, 0x80u, 3); /* Command ID: 100 */
    ht1621_write_bits_msb(io, cmd, 9);   /* 8-bit cmd + 1 trailing '0' bit */
    io->delay_us(2);
    io->cs_write(true);
}

void mt05_lcd_init(mt05_lcd_t *lcd, const mt05_lcd_io_t *io) {
    memset(lcd, 0, sizeof(*lcd));
    lcd->io = *io;

    lcd->io.cs_write(true);
    lcd->io.wr_write(false);
    lcd->io.data_write(false);
    lcd->io.delay_us(5);

    /* Exact stock init burst (sub_08002114) */
    lcd->io.cs_write(false);
    lcd->io.delay_us(20);
    ht1621_write_bits_msb(&lcd->io, 0x80u, 3);
    ht1621_write_bits_msb(&lcd->io, HT1621_CMD_SYS_EN, 9);
    ht1621_write_bits_msb(&lcd->io, HT1621_CMD_LCD_OFF, 9);
    ht1621_write_bits_msb(&lcd->io, HT1621_CMD_TIMER_DIS, 9);
    ht1621_write_bits_msb(&lcd->io, HT1621_CMD_WDT_DIS, 9);
    ht1621_write_bits_msb(&lcd->io, HT1621_CMD_BIAS_1_3, 9);
    lcd->io.delay_us(20);
    lcd->io.cs_write(true);

    mt05_lcd_flush(lcd);
}

void mt05_lcd_set_power(mt05_lcd_t *lcd, bool on) {
    ht1621_send_cmd(&lcd->io, on ? HT1621_CMD_LCD_ON : HT1621_CMD_LCD_OFF);
}

void mt05_lcd_clear(mt05_lcd_t *lcd) {
    memset(lcd->logical_buf, 0, sizeof(lcd->logical_buf));
}

void mt05_lcd_fill_all(mt05_lcd_t *lcd) {
    memset(lcd->logical_buf, 0xFF, sizeof(lcd->logical_buf));
    mt05_lcd_set_icon(lcd, MT05_ICON_UNUSED_0x77, false);
}

void mt05_lcd_set_char(mt05_lcd_t *lcd, uint8_t pos, char ch) {
    if (pos >= 17u) {
        return;
    }
    uint8_t mask;
    if (ch >= '0' && ch <= '9') {
        mask = k_font_digits[ch - '0'];
    } else if (ch >= 'A' && ch <= 'Z') {
        mask = k_font_upper[ch - 'A'];
    } else if (ch >= 'a' && ch <= 'z') {
        mask = k_font_lower[ch - 'a'];
    } else if (ch == ' ') {
        mask = 0x00u;
    } else {
        mask = 0x40u; /* '-' (segment G) */
    }
    lcd->logical_buf[pos] = mask;
}

void mt05_lcd_set_string(mt05_lcd_t *lcd, uint8_t pos, const char *str) {
    while (*str && pos < 17u) {
        mt05_lcd_set_char(lcd, pos++, *str++);
    }
}

void mt05_lcd_set_icon(mt05_lcd_t *lcd, mt05_icon_t icon, bool on) {
    if ((int)icon < 119 || (int)icon > 137) {
        return;
    }
    uint8_t k = (uint8_t)((int)icon - 119);
    uint8_t byte_idx = (uint8_t)(17u + (k >> 3));
    uint8_t bit_mask = (uint8_t)(1u << (k & 7u));
    if (on) {
        lcd->logical_buf[byte_idx] |= bit_mask;
    } else {
        lcd->logical_buf[byte_idx] &= (uint8_t)~bit_mask;
    }
}

void mt05_lcd_set_static_labels(mt05_lcd_t *lcd, bool on) {
    for (int ic = MT05_ICON_STATIC_1; ic <= MT05_ICON_STATIC_7; ic++) {
        mt05_lcd_set_icon(lcd, (mt05_icon_t)ic, on);
    }
}

static void put_uint_fixed(mt05_lcd_t *lcd, uint8_t pos, uint16_t val, uint8_t width, bool space_pad) {
    char buf[5];
    if (width > 4u) {
        width = 4u;
    }
    for (int i = (int)width - 1; i >= 0; i--) {
        if (val == 0 && space_pad && i < (int)width - 1) {
            buf[i] = ' ';
        } else {
            buf[i] = (char)('0' + (val % 10u));
            val /= 10u;
        }
    }
    for (uint8_t i = 0; i < width; i++) {
        mt05_lcd_set_char(lcd, (uint8_t)(pos + i), buf[i]);
    }
}

void mt05_lcd_set_co2(mt05_lcd_t *lcd, uint16_t ppm) {
    if (ppm > 9999u) {
        ppm = 9999u;
    }
    put_uint_fixed(lcd, 0, ppm, 4, false);
}

void mt05_lcd_set_tvoc(mt05_lcd_t *lcd, uint16_t milli_mg_m3) {
    if (milli_mg_m3 > 1999u) {
        milli_mg_m3 = 1999u; /* Digit 4 only has 2 physical segments ('0' / '1') */
    }
    put_uint_fixed(lcd, 4, milli_mg_m3, 4, false);
}

void mt05_lcd_set_hcho(mt05_lcd_t *lcd, uint16_t milli_mg_m3) {
    if (milli_mg_m3 > 9999u) {
        milli_mg_m3 = 9999u;
    }
    put_uint_fixed(lcd, 8, milli_mg_m3, 4, false);
}

void mt05_lcd_set_temp(mt05_lcd_t *lcd, int16_t temp, bool deg_f) {
    mt05_lcd_set_char(lcd, 12, ' ');
    if (temp > 99) {
        if (temp > 199) {
            temp = 199;
        }
        put_uint_fixed(lcd, 12, (uint16_t)temp, 3, false);
    } else if (temp < 0) {
        int16_t abs_t = (int16_t)(-temp);
        if (abs_t > 9) {
            abs_t = 9;
        }
        mt05_lcd_set_char(lcd, 13, '-');
        mt05_lcd_set_char(lcd, 14, (char)('0' + abs_t));
    } else {
        put_uint_fixed(lcd, 13, (uint16_t)temp, 2, false);
    }
    mt05_lcd_set_icon(lcd, MT05_ICON_DEG_C, !deg_f);
    mt05_lcd_set_icon(lcd, MT05_ICON_DEG_F, deg_f);
}

void mt05_lcd_set_humi(mt05_lcd_t *lcd, uint8_t rh_percent) {
    if (rh_percent > 99u) {
        rh_percent = 99u;
    }
    put_uint_fixed(lcd, 15, rh_percent, 2, true);
}

void mt05_lcd_set_battery(mt05_lcd_t *lcd, uint8_t level_0_to_3) {
    if (level_0_to_3 > 3u) {
        level_0_to_3 = 3u;
    }
    for (uint8_t i = 0; i < 4u; i++) {
        mt05_lcd_set_icon(lcd, (mt05_icon_t)(MT05_ICON_BATT_FRAME + i), i <= level_0_to_3);
    }
}

void mt05_lcd_set_bar(mt05_lcd_t *lcd, mt05_bar_t bar) {
    for (int i = 0; i < 4; i++) {
        mt05_lcd_set_icon(lcd, (mt05_icon_t)(MT05_ICON_BAR_GREEN + i), (int)bar == i);
    }
}

void mt05_lcd_set_speaker(mt05_lcd_t *lcd, bool on) {
    mt05_lcd_set_icon(lcd, MT05_ICON_SPEAKER, on);
}

void mt05_lcd_render(mt05_lcd_t *lcd) {
    memset(lcd->raw_buf, 0, sizeof(lcd->raw_buf));
    uint16_t idx = 0;
    for (uint8_t i = 0; i < 20u; i++) {
        uint8_t nbits = (i < 17u) ? 7u : ((i < 19u) ? 8u : 3u);
        uint8_t val = lcd->logical_buf[i];
        for (uint8_t b = 0; b < nbits; b++) {
            if (val & (uint8_t)(1u << b)) {
                uint8_t byte_i = k_seg_map[idx][0];
                uint8_t bit_i  = k_seg_map[idx][1];
                lcd->raw_buf[byte_i] |= (uint8_t)(1u << bit_i);
            }
            idx++;
        }
    }
}

void mt05_lcd_flush(mt05_lcd_t *lcd) {
    mt05_lcd_render(lcd);

    /* Write all 16 bytes (32 x 4-bit addresses) sequentially starting at addr 0 */
    lcd->io.cs_write(false);
    lcd->io.delay_us(2);
    ht1621_write_bits_msb(&lcd->io, 0xA0u, 3); /* WRITE mode: 101 */
    ht1621_write_bits_msb(&lcd->io, 0x00u, 6); /* Start address: 0 */
    for (uint8_t i = 0; i < 16u; i++) {
        ht1621_write_bits_msb(&lcd->io, lcd->raw_buf[i], 8);
    }
    lcd->io.delay_us(2);
    lcd->io.cs_write(true);

    /* Re-assert LCD ON (matches stock sub_080026BC) */
    lcd->io.wr_write(false);
    lcd->io.data_write(false);
    ht1621_send_cmd(&lcd->io, HT1621_CMD_LCD_ON);
}
