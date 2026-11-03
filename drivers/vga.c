#include "../kernel/include/kernel.h"

// Memori video VGA Text Mode dimulai dari alamat 0xB8000
static unsigned short* const VGA_MEMORY = (unsigned short*) 0xB8000;
static const int VGA_WIDTH = 80;
static const int VGA_HEIGHT = 25;

static int vga_row = 0;
static int vga_column = 0;
static unsigned char vga_color = 0x07; // Warna teks default: Putih dengan background Hitam

// Menentukan warna teks dan latar belakang
void vga_set_color(unsigned char fg, unsigned char bg) {
    vga_color = fg | (bg << 4);
}

// Membersihkan seluruh layar VGA
void vga_clear(void) {
    for (int y = 0; y < VGA_HEIGHT; y++) {
        for (int x = 0; x < VGA_WIDTH; x++) {
            const int index = y * VGA_WIDTH + x;
            VGA_MEMORY[index] = (unsigned short)' ' | ((unsigned short)vga_color << 8);
        }
    }
    vga_row = 0;
    vga_column = 0;
}

// Menampilkan satu karakter ke layar VGA
void vga_putchar(char c) {
    if (c == '\n') {
        vga_column = 0;
        if (++vga_row == VGA_HEIGHT) {
            vga_row = 0; // Simple wrap-around jika layar penuh
        }
        return;
    }

    const int index = vga_row * VGA_WIDTH + vga_column;
    VGA_MEMORY[index] = (unsigned short)c | ((unsigned short)vga_color << 8);

    if (++vga_column == VGA_WIDTH) {
        vga_column = 0;
        if (++vga_row == VGA_HEIGHT) {
            vga_row = 0;
        }
    }
}

// Menampilkan string/teks ke layar VGA
void vga_print(const char* str) {
    for (int i = 0; str[i] != '\0'; i++) {
        vga_putchar(str[i]);
    }
}