#include "mart.h"

#define VGA_WIDTH 80
#define VGA_HEIGHT 25
#define SCROLLBACK_LINES 256
static uint16_t* const VGA_BUFFER = (uint16_t*)0xB8000;
static uint16_t terminal_lines[SCROLLBACK_LINES][VGA_WIDTH];
static size_t term_line = 0;
static size_t oldest_line = 0;
static size_t view_offset = 0;

static size_t term_col = 0;
static uint8_t term_color = 0x0F; // White on Black

static void term_update_cursor(void) {
    size_t live_top = term_line >= VGA_HEIGHT - 1 ? term_line - (VGA_HEIGHT - 1) : 0;
    if (view_offset != 0) {
        outb(0x3D4, 0x0A);
        outb(0x3D5, inb(0x3D5) | 0x20);
        return;
    }

    outb(0x3D4, 0x0A);
    outb(0x3D5, inb(0x3D5) & (uint8_t)~0x20);
    uint16_t position = (uint16_t)((term_line - live_top) * VGA_WIDTH + term_col);
    outb(0x3D4, 0x0F);
    outb(0x3D5, (uint8_t)(position & 0xFF));
    outb(0x3D4, 0x0E);
    outb(0x3D5, (uint8_t)(position >> 8));
}

static inline uint16_t vga_entry(unsigned char uc, uint8_t color) {
    return (uint16_t)uc | (uint16_t)color << 8;
}

void term_set_color(uint8_t fg, uint8_t bg) {
    term_color = fg | (bg << 4);
}

void term_clear(void) {
    uint16_t blank = vga_entry(' ', term_color);
    for (size_t y = 0; y < SCROLLBACK_LINES; y++)
        for (size_t x = 0; x < VGA_WIDTH; x++) terminal_lines[y][x] = blank;
    term_line = 0;
    oldest_line = 0;
    term_col = 0;
    view_offset = 0;
    for (size_t i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++) VGA_BUFFER[i] = blank;
    term_update_cursor();
}

static void redraw_view(void) {
    size_t live_top = term_line >= VGA_HEIGHT - 1 ? term_line - (VGA_HEIGHT - 1) : 0;
    size_t top = live_top - view_offset;
    for (size_t y = 0; y < VGA_HEIGHT; y++) {
        size_t line = top + y;
        for (size_t x = 0; x < VGA_WIDTH; x++)
            VGA_BUFFER[y * VGA_WIDTH + x] = line < oldest_line ? vga_entry(' ', term_color) : terminal_lines[line % SCROLLBACK_LINES][x];
    }
    term_update_cursor();
}

void term_scroll_view(int lines) {
    size_t live_top = term_line >= VGA_HEIGHT - 1 ? term_line - (VGA_HEIGHT - 1) : 0;
    size_t max_offset = live_top - oldest_line;
    if (lines < 0) {
        size_t amount = (size_t)(-lines);
        view_offset = amount > view_offset ? 0 : view_offset - amount;
    } else {
        view_offset += (size_t)lines;
        if (view_offset > max_offset) view_offset = max_offset;
    }
    redraw_view();
}

void term_init(void) {
    term_set_color(15, 0);
    term_clear();
}

static void advance_line(void) {
    term_line++;
    if (term_line >= SCROLLBACK_LINES) oldest_line = term_line - SCROLLBACK_LINES + 1;
    for (size_t x = 0; x < VGA_WIDTH; x++) terminal_lines[term_line % SCROLLBACK_LINES][x] = vga_entry(' ', term_color);
}

void term_putchar(char c) {
    view_offset = 0;
    if (c == '\n') {
        term_col = 0;
        advance_line();
        redraw_view();
        return;
    }
    if (c == '\b') {
        if (term_col > 0) {
            term_col--;
            terminal_lines[term_line % SCROLLBACK_LINES][term_col] = vga_entry(' ', term_color);
            redraw_view();
        }
        return;
    }
    terminal_lines[term_line % SCROLLBACK_LINES][term_col] = vga_entry(c, term_color);
    term_col++;
    if (term_col >= VGA_WIDTH) {
        term_col = 0;
        advance_line();
    }
    redraw_view();
}

// Kunci cetak: interrupt dimatikan selama satu kali kprint agar teks dari beberapa
// thread tidak tercampur saat thread di-preempt di tengah baris.
static inline uint32_t print_lock(void) {
    uint32_t flags;
    asm volatile("pushfl; popl %0; cli" : "=r"(flags) : : "memory");
    return flags;
}

static inline void print_unlock(uint32_t flags) {
    if (flags & 0x200) asm volatile("sti" : : : "memory");
}

void kprint(const char* str) {
    uint32_t flags = print_lock();
    for (size_t i = 0; str[i] != '\0'; i++) {
        term_putchar(str[i]);
    }
    print_unlock(flags);
}

void kprint_int(int num) {
    uint32_t flags = print_lock();
    if (num == 0) {
        term_putchar('0');
        print_unlock(flags);
        return;
    }
    if (num < 0) {
        term_putchar('-');
        num = -num;
    }
    char buf[16];
    int i = 0;
    while (num > 0) {
        buf[i++] = (num % 10) + '0';
        num /= 10;
    }
    while (--i >= 0) {
        term_putchar(buf[i]);
    }
    print_unlock(flags);
}

// ==========================================
// HELPER TABEL (dipakai threads, rr, race, katalog, vfs, meminfo)
// Pola satu baris: tbl_cell(...) berulang, lalu tbl_end().
// ==========================================
void tbl_border(const int* widths, int cols) {
    char line[96];
    int n = 0;
    line[n++] = '+';
    for (int c = 0; c < cols; c++) {
        for (int i = 0; i < widths[c] + 2 && n < 92; i++) line[n++] = '-';
        line[n++] = '+';
    }
    line[n++] = '\n';
    line[n] = '\0';
    kprint(line);
}

// Satu sel: "| isi<padding> ". right=true -> rata kanan (cocok untuk angka).
void tbl_cell(const char* text, int width, bool right) {
    char buf[96];
    int n = 0;
    int len = (int)strlen(text);
    if (width > 76) width = 76;
    if (len > width) len = width;          // teks terlalu panjang dipotong
    buf[n++] = '|';
    buf[n++] = ' ';
    if (right) for (int i = len; i < width; i++) buf[n++] = ' ';
    for (int i = 0; i < len; i++) buf[n++] = text[i];
    if (!right) for (int i = len; i < width; i++) buf[n++] = ' ';
    buf[n++] = ' ';
    buf[n] = '\0';
    kprint(buf);
}

void tbl_cell_int(int value, int width) {
    char buf[16];
    int n = 0;
    bool neg = value < 0;
    unsigned int v = neg ? (unsigned int)(-value) : (unsigned int)value;
    char tmp[12];
    int t = 0;
    if (v == 0) tmp[t++] = '0';
    while (v > 0) { tmp[t++] = (char)('0' + v % 10); v /= 10; }
    if (neg) buf[n++] = '-';
    while (t > 0) buf[n++] = tmp[--t];
    buf[n] = '\0';
    tbl_cell(buf, width, true);
}

void tbl_end(void) {
    kprint("|\n");
}

// PS/2 Keyboard Scancode Set 1 -> ASCII
static const char scancode_ascii[128] = {
    0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
    0, '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*', 0, ' ', 0
};

static bool keyboard_shift = false;
static bool keyboard_caps_lock = false;

static char shifted_ascii(uint8_t sc, char normal) {
    if (sc >= 0x02 && sc <= 0x0D) {
        static const char shifted_digits[] = "!@#$%^&*()_+";
        return shifted_digits[sc - 0x02];
    }
    switch (sc) {
        case 0x1A: return '{';
        case 0x1B: return '}';
        case 0x27: return ':';
        case 0x28: return '"';
        case 0x29: return '~';
        case 0x2B: return '|';
        case 0x33: return '<';
        case 0x34: return '>';
        case 0x35: return '?';
        default:
            if (normal >= 'a' && normal <= 'z') return (char)(normal - 'a' + 'A');
            return normal;
    }
}

char keyboard_getchar(void) {
    while (1) {
        if (inb(0x64) & 1) {
            uint8_t sc = inb(0x60);
            if (sc == 0xE0) {
                while (!(inb(0x64) & 1)) asm volatile("hlt");
                sc = inb(0x60);
                if (sc == 0x48) return (char)0x80; // Arrow up
                if (sc == 0x50) return (char)0x81; // Arrow down
                continue;
            }
            if (sc == 0x2A || sc == 0x36) { keyboard_shift = true; continue; }
            if (sc == 0xAA || sc == 0xB6) { keyboard_shift = false; continue; }
            if (sc == 0x3A) { keyboard_caps_lock = !keyboard_caps_lock; continue; }
            if (!(sc & 0x80) && sc < 128) {
                char c = scancode_ascii[sc];
                if (c != 0) {
                    if (c >= 'a' && c <= 'z') {
                        if (keyboard_shift != keyboard_caps_lock) c = (char)(c - 'a' + 'A');
                    } else if (keyboard_shift) {
                        c = shifted_ascii(sc, c);
                    }
                    return c;
                }
            }
        }
        asm volatile("hlt"); // Hemat CPU sambil nunggu interrupt berikutnya
    }
}

// String helper implementations
size_t strlen(const char* str) {
    size_t len = 0;
    while (str[len]) len++;
    return len;
}

int strcmp(const char* s1, const char* s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(const unsigned char*)s1 - *(const unsigned char*)s2;
}

int strncmp(const char* s1, const char* s2, size_t n) {
    while (n && *s1 && (*s1 == *s2)) {
        ++s1;
        ++s2;
        --n;
    }
    if (n == 0) return 0;
    return *(unsigned char*)s1 - *(unsigned char*)s2;
}

char* strcpy(char* dest, const char* src) {
    char* saved = dest;
    while (*src) {
        *dest++ = *src++;
    }
    *dest = 0;
    return saved;
}

static char to_lower(char c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

char ascii_to_lower(char c) { return to_lower(c); }

bool str_contains_icase(const char* haystack, const char* needle) {
    if (!*needle) return true;
    for (size_t i = 0; haystack[i]; i++) {
        size_t j = 0;
        while (needle[j] && haystack[i + j] &&
               to_lower(haystack[i + j]) == to_lower(needle[j])) {
            j++;
        }
        if (!needle[j]) return true;
    }
    return false;
}

int atoi(const char* str) {
    int res = 0;
    int sign = 1;
    size_t i = 0;
    if (str[0] == '-') {
        sign = -1;
        i++;
    }
    for (; str[i] >= '0' && str[i] <= '9'; i++) {
        res = res * 10 + (str[i] - '0');
    }
    return res * sign;
}