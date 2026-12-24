#ifndef MT05_LCD_H
#define MT05_LCD_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Portable HT1621 / TM1621 / VK1621 driver for the MT05_5IN1_V2 Air Quality Detector VA LCD.
 *
 * Original onboard wiring (Puya PY32F002BF15P6, TSSOP20):
 *   DATA      -> PA0 (Pin 16)
 *   WR        -> PB0 (Pin 15)
 *   CS        -> PB1 (Pin 14)
 *   Backlight -> PB2 (Pin 13, drives Q1 -> BL-, active HIGH, 200 Hz PWM)
 *
 * All segment mappings were extracted directly from the stock firmware and
 * bit-for-bit verified against a live SRAM snapshot of the running device.
 */

typedef enum {
    MT05_BAR_NONE   = -1,
    MT05_BAR_GREEN  = 0,  /* Stock threshold: CO2 < 700 ppm */
    MT05_BAR_YELLOW = 1,  /* Stock threshold: 700 <= CO2 < 1000 ppm */
    MT05_BAR_ORANGE = 2,  /* Stock threshold: 1000 <= CO2 < 1600 ppm */
    MT05_BAR_RED    = 3   /* Stock threshold: CO2 >= 1600 ppm */
} mt05_bar_t;

typedef enum {
    MT05_ICON_UNUSED_0x77 = 119, /* B00.b4 - explicitly cleared in stock test mode */
    MT05_ICON_BATT_FRAME  = 120, /* B15.b0 - Battery outline / level 0 */
    MT05_ICON_BATT_BAR1   = 121, /* B15.b2 - Battery bar 1 */
    MT05_ICON_BATT_BAR2   = 122, /* B15.b3 - Battery bar 2 */
    MT05_ICON_BATT_BAR3   = 123, /* B15.b1 - Battery bar 3 */
    MT05_ICON_SPEAKER     = 124, /* B03.b4 - Alarm speaker icon */
    MT05_ICON_STATIC_1    = 125, /* B01.b4 - Static label group 1 */
    MT05_ICON_STATIC_2    = 126, /* B04.b7 - Static label group 2 */
    MT05_ICON_STATIC_3    = 127, /* B10.b3 - Static label group 3 */
    MT05_ICON_STATIC_4    = 128, /* B09.b3 - Static label group 4 */
    MT05_ICON_STATIC_5    = 129, /* B15.b7 - Static label group 5 */
    MT05_ICON_STATIC_6    = 130, /* B11.b3 - Static label group 6 */
    MT05_ICON_STATIC_7    = 131, /* B06.b7 - Static label group 7 */
    MT05_ICON_DEG_C       = 132, /* B07.b7 - °C unit */
    MT05_ICON_DEG_F       = 133, /* B08.b7 - °F unit */
    MT05_ICON_BAR_GREEN   = 134, /* B04.b3 - Green bar pointer triangle */
    MT05_ICON_BAR_YELLOW  = 135, /* B04.b2 - Yellow bar pointer triangle */
    MT05_ICON_BAR_ORANGE  = 136, /* B04.b1 - Orange bar pointer triangle */
    MT05_ICON_BAR_RED     = 137  /* B04.b0 - Red bar pointer triangle */
} mt05_icon_t;

typedef struct {
    void (*cs_write)(bool high);
    void (*wr_write)(bool high);
    void (*data_write)(bool high);
    void (*delay_us)(uint32_t us);
} mt05_lcd_io_t;

typedef struct {
    mt05_lcd_io_t io;
    uint8_t logical_buf[20]; /* 17 digits (7-bit each) + 3 icon bitfield bytes */
    uint8_t raw_buf[16];     /* 16 bytes = 32 x 4-bit HT1621 RAM words */
} mt05_lcd_t;

/* Initialize IO idle state and send HT1621 setup commands (SYS EN, BIAS 1/3 4-COM, LCD ON). */
void mt05_lcd_init(mt05_lcd_t *lcd, const mt05_lcd_io_t *io);

/* Turn LCD segment output ON or OFF (does not control LED backlight PB2). */
void mt05_lcd_set_power(mt05_lcd_t *lcd, bool on);

/* Clear the logical framebuffer (call mt05_lcd_flush to push to display). */
void mt05_lcd_clear(mt05_lcd_t *lcd);

/* Turn all segments ON (useful for panel check). */
void mt05_lcd_fill_all(mt05_lcd_t *lcd);

/* Put a single ASCII character ('0'-'9', 'A'-'Z', 'a'-'z', ' ', '-') at digit index 0..16. */
void mt05_lcd_set_char(mt05_lcd_t *lcd, uint8_t pos, char ch);

/* Put a null-terminated string starting at digit index pos. */
void mt05_lcd_set_string(mt05_lcd_t *lcd, uint8_t pos, const char *str);

/* Enable or disable a specific icon (MT05_ICON_*). */
void mt05_lcd_set_icon(mt05_lcd_t *lcd, mt05_icon_t icon, bool on);

/* Enable/disable all 7 static label groups (titles, units, decimal points, divider lines, color bar). */
void mt05_lcd_set_static_labels(mt05_lcd_t *lcd, bool on);

/* High-level field setters (matching original screen layout): */
void mt05_lcd_set_co2(mt05_lcd_t *lcd, uint16_t ppm);            /* 0..9999 -> digits 0..3 */
void mt05_lcd_set_hcho(mt05_lcd_t *lcd, uint16_t milli_mg_m3);   /* 0..9999 -> 0.000..9.999 mg/m3 (digits 8..11) */
void mt05_lcd_set_tvoc(mt05_lcd_t *lcd, uint16_t milli_mg_m3);   /* 0..1999 -> 0.000..1.999 mg/m3 (digits 4..7; digit 4 only supports '0'/'1'/blank) */
void mt05_lcd_set_temp(mt05_lcd_t *lcd, int16_t temp, bool deg_f); /* -9..199 -> digits 12..14 + °C/°F */
void mt05_lcd_set_humi(mt05_lcd_t *lcd, uint8_t rh_percent);     /* 0..99 -> digits 15..16 */
void mt05_lcd_set_battery(mt05_lcd_t *lcd, uint8_t level_0_to_3);/* 0=outline only, 1..3=bars */
void mt05_lcd_set_bar(mt05_lcd_t *lcd, mt05_bar_t bar);          /* Bottom 4-color indicator arrow */
void mt05_lcd_set_speaker(mt05_lcd_t *lcd, bool on);             /* Alarm speaker icon */

/* Compile logical_buf -> raw_buf (16 bytes) without touching IO (useful for testing). */
void mt05_lcd_render(mt05_lcd_t *lcd);

/* Render logical_buf -> raw_buf and clock all 16 bytes + LCD_ON command to HT1621. */
void mt05_lcd_flush(mt05_lcd_t *lcd);

#ifdef __cplusplus
}
#endif

#endif /* MT05_LCD_H */
