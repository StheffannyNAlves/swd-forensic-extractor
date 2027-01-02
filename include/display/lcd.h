#ifndef LCD_H
#define LCD_H

#include <stdint.h>

#define LCD_COMMAND 0x00
#define LCD_CHARACTER 0x01
#define LCD_ICON_ALERT "\x01"
#define LCD_ICON_OK "\x02"
#define LCD_ICON_LOCK "\x03"
#define LCD_ICON_BOLT "\x04"
#define LCD_ICON_CHIP "\x05"
#define LCD_ICON_LINK "\x06"
#define LCD_ICON_BOX "\x07"
#define LCD_ICON_FULL "\xFF"

void lcd_set_progress(uint8_t percent);

void lcd_bus_init(void);
void lcd_init(void);
void lcd_clear(void);
void lcd_set_state(const char *state_name);
void lcd_set_error(const char *error_code);

#endif
