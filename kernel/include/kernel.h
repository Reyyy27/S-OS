#ifndef KERNEL_H
#define KERNEL_H

#define NULL ((void*)0)
typedef unsigned int size_t;

// VGA Driver Functions
void vga_clear(void);
void vga_putchar(char c);
void vga_print(const char* str);
void vga_set_color(unsigned char fg, unsigned char bg);

// Serial Driver Functions
int serial_init(void);
void serial_putchar(char c);
char serial_getchar(void);
void serial_print(const char* str);

// Common Utility Functions
void kprintf(const char* fmt, ...);

#endif