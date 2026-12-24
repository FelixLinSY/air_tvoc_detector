#ifndef LCD_ANIM_H
#define LCD_ANIM_H

#include "mt05_lcd.h"

/* Runs a smooth boot-up marquee animation across all rows, battery bars, and 4-color bar arrows. */
void lcd_run_boot_marquee(mt05_lcd_t *lcd, void (*delay_and_feed_ms)(uint32_t ms));

#endif /* LCD_ANIM_H */
