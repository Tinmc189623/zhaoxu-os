#ifndef ZHAOXU_CONSOLE_H
#define ZHAOXU_CONSOLE_H

#include <boot.h>
#include <types.h>

enum console_color {
    COLOR_BLACK = 0,
    COLOR_BLUE,
    COLOR_GREEN,
    COLOR_CYAN,
    COLOR_RED,
    COLOR_MAGENTA,
    COLOR_BROWN,
    COLOR_LIGHT_GRAY,
    COLOR_DARK_GRAY,
    COLOR_LIGHT_BLUE,
    COLOR_LIGHT_GREEN,
    COLOR_LIGHT_CYAN,
    COLOR_LIGHT_RED,
    COLOR_PINK,
    COLOR_YELLOW,
    COLOR_WHITE
};

void console_init(const struct boot_info *bi);
void console_clear(void);
void console_putc(char c);
void console_write(const char *s);
void console_write_n(const char *s, usize length);
void console_set_color(enum console_color fg, enum console_color bg);
void console_reset_color(void);
void console_set_sink(void (*sink)(char c));
/* Optional screen console that honours text colours (the setup disc's
 * framebuffer console); char sinks only receive glyphs, not attributes. */
void console_set_color_sink(void (*sink)(enum console_color fg,
                                         enum console_color bg));
/* Clear the screen console and home its cursor (the setup disc's fbcon). */
void console_set_clear_sink(void (*sink)(void));
/* Keep kernel diagnostics (kprintf) off the screen while a text installer
 * owns it; the log ring and serial still receive them. */
void console_write_kernel(const char *s);
void console_set_kernel_mute(int muted);
u32 console_columns(void);
u32 console_rows(void);
int console_has_framebuffer(void);
int console_read_char(void);
int console_has_input(void);
void console_backspace(void);

#endif
