#include "lcd_anim.h"
#include "config.h"

/* Direct 7-segment bitmask helper (bit0=A, bit1=B, bit2=C, bit3=D, bit4=E, bit5=F, bit6=G) */
static void set_raw_digit(mt05_lcd_t *lcd, uint8_t pos, uint8_t seg_mask) {
    if (pos < 17u) {
        lcd->logical_buf[pos] = seg_mask;
    }
}

/* Put a mask into logical row r (0=CO2, 1=HCHO, 2=TVOC, 3=TEMP+HUMI), col c (0..3) */
static void set_grid_mask(mt05_lcd_t *lcd, uint8_t row, uint8_t col, uint8_t seg_mask) {
    static const uint8_t k_row_pos[4][4] = {
        {  0u,  1u,  2u,  3u }, /* Row 0: CO2 (4 digits) */
        {  8u,  9u, 10u, 11u }, /* Row 1: HCHO (4 digits) */
        {  4u,  5u,  6u,  7u }, /* Row 2: TVOC (4 digits; col 0 has 2 physical segs) */
        { 13u, 14u, 15u, 16u }  /* Row 3: TEMP (2 digits) + HUMI (2 digits) */
    };
    if (row < 4u && col < 4u) {
        uint8_t pos = k_row_pos[row][col];
        /* Digit 4 (TVOC col 0) only has 2 physical segments: B13.b7 (A,D,E,F,G) + B14.b7 (B,C) */
        if (pos == 4u && seg_mask != 0u) {
            seg_mask = (seg_mask == 0x40u) ? 0x06u : 0x3Fu;
        }
        set_raw_digit(lcd, pos, seg_mask);
    }
}

void lcd_run_boot_marquee(mt05_lcd_t *lcd, void (*delay_and_feed_ms)(uint32_t ms)) {
#if !BOOT_MARQUEE_ENABLED
    (void)lcd;
    (void)delay_and_feed_ms;
    return;
#else
    /* Color bar bounce pattern: Green -> Yellow -> Orange -> Red -> Orange -> Yellow -> Green */
    static const mt05_bar_t k_bar_seq[6] = {
        MT05_BAR_GREEN, MT05_BAR_YELLOW, MT05_BAR_ORANGE,
        MT05_BAR_RED,   MT05_BAR_ORANGE, MT05_BAR_YELLOW
    };
    /* 7-segment comet frames for diagonal wave: lead '-', peak '0', trail '=', off */
    static const uint8_t k_wave_glyph[4] = { 0x40u, 0x3Fu, 0x09u, 0x00u };
    /* Perimeter 2-segment comet spinner: A+B, B+C, C+D, D+E, E+F, F+A */
    static const uint8_t k_spin_glyph[6] = { 0x03u, 0x06u, 0x0Cu, 0x18u, 0x30u, 0x21u };

    /* Stage 1: Diagonal cascade marquee wave across all 4 rows (15 frames) */
    for (uint8_t f = 0; f < 15u; f++) {
        mt05_lcd_clear(lcd);
        mt05_lcd_set_static_labels(lcd, true);
        mt05_lcd_set_icon(lcd, MT05_ICON_DEG_C, true);
        mt05_lcd_set_battery(lcd, (uint8_t)((f / 3u) % 4u));
        mt05_lcd_set_bar(lcd, k_bar_seq[f % 6u]);

        for (uint8_t r = 0; r < 4u; r++) {
            for (uint8_t c = 0; c < 4u; c++) {
                int age = (int)f - (int)(r * 2u + c);
                if (age >= 0 && age < 4) {
                    set_grid_mask(lcd, r, c, k_wave_glyph[age]);
                }
            }
        }
        mt05_lcd_flush(lcd);
        delay_and_feed_ms(BOOT_MARQUEE_STEP_MS);
    }

    /* Stage 2: Smooth 7-segment ribbon spinner on CO2 + dash sweep on lower rows (12 frames) */
    for (uint8_t f = 0; f < 12u; f++) {
        mt05_lcd_clear(lcd);
        mt05_lcd_set_static_labels(lcd, true);
        mt05_lcd_set_icon(lcd, MT05_ICON_DEG_C, true);
        mt05_lcd_set_battery(lcd, (uint8_t)((f < 3u) ? f : 3u));
        mt05_lcd_set_bar(lcd, k_bar_seq[(11u - f) % 6u]);

        for (uint8_t c = 0; c < 4u; c++) {
            set_grid_mask(lcd, 0u, c, k_spin_glyph[(f + c) % 6u]);
            /* Lower rows: sweeping horizontal '-' bar */
            uint8_t active_col = (uint8_t)((f + 1u) % 4u);
            set_grid_mask(lcd, 1u, c, (c == active_col) ? 0x40u : 0x00u);
            set_grid_mask(lcd, 2u, c, (c == (3u - active_col)) ? 0x40u : 0x00u);
            set_grid_mask(lcd, 3u, c, (c == active_col) ? 0x40u : 0x00u);
        }
        mt05_lcd_flush(lcd);
        delay_and_feed_ms(BOOT_MARQUEE_STEP_MS);
    }

    /* Stage 3: Brief crisp all-segments reveal check (220 ms) */
    mt05_lcd_fill_all(lcd);
    mt05_lcd_flush(lcd);
    delay_and_feed_ms(220u);

    mt05_lcd_clear(lcd);
    mt05_lcd_flush(lcd);
#endif
}
