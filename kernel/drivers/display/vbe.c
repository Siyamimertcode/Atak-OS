#include <stdint.h>
#include "paging.h"
#include "serial.h"
#include "vbe.h"
#include "cpu.h"
#include "string.h"
#include "fs.h"
#include "rtc.h"
#include "usermode.h"
#define ATAK_SHELL
#include "ui_theme.h"
#include "desktop.h"
#include "process.h"
extern volatile uint32_t timer_ticks;
#include "ui_assets.h"
#include "net.h"
#include "storage.h"
#include "live.h"
#include "display_driver.h"
#include "io.h"
#include "mouse.h"
extern disk_fs_node_t dir_cache[MAX_FILES];
typedef struct {
    uint16_t attributes;
    uint8_t  win_a, win_b;
    uint16_t granularity;
    uint16_t winsize;
    uint16_t segment_a, segment_b;
    uint32_t real_fct_ptr;
    uint16_t pitch;
    uint16_t width;
    uint16_t height;
    uint8_t  w_char, y_char, planes, bpp, banks;
    uint8_t  memory_model, bank_size, image_pages;
    uint8_t  reserved0;
    uint8_t  red_mask, red_position;
    uint8_t  green_mask, green_position;
    uint8_t  blue_mask, blue_position;
    uint8_t  rsv_mask, rsv_position;
    uint8_t  direct_color_attributes;
    uint32_t framebuffer;
    uint32_t off_screen_mem_off;
    uint16_t off_screen_mem_size;
    uint8_t  reserved1[206];
} __attribute__((packed)) vbe_mode_info_t;

vbe_mode_info_t* mode_info = (vbe_mode_info_t*)0x6100;

extern uint8_t inb(uint16_t port);
extern void outb(uint16_t port, uint8_t val);

static uint8_t* backbuffer = (uint8_t*)0x800000;
static uint8_t* wallpaper_buffer = (uint8_t*)0x1000000;
static uint8_t* window_buffer = (uint8_t*)0x1800000;
static uint8_t* composition_buffer = (uint8_t*)0x2000000;
static uint8_t* framebuffer = 0;
static int wallpaper_init = 0;

volatile int gui_needs_redraw = 1;

static uint8_t* current_target = (uint8_t*)0x800000;
static uint32_t current_target_width = 0;

void vbe_put_pixel_to(uint8_t* buffer, uint32_t buf_width, int x, int y, uint32_t color);

static void draw_desktop_background(void);

static void vbe_memcpy_local(void* dest, const void* src, uint32_t count) {
    memcpy(dest, src, count);
}

static uint8_t* vbe_frontbuffer(void) {
    if (framebuffer) return framebuffer;
    if (!mode_info->framebuffer) return 0;
    return (uint8_t*)(uintptr_t)mode_info->framebuffer;
}

static void vbe_memcpy_fast(void* dest, const void* src, uint32_t count) {
    vbe_memcpy_local(dest, src, count);
}

static void vbe_memset_fast(void* dest, uint32_t color, uint32_t count_bytes) {
    uint32_t* pixels = (uint32_t*)dest;
    uint32_t count = count_bytes / 4U;
    for (uint32_t i = 0; i < count; i++) {
        pixels[i] = color;
    }
}

static void vbe_alpha_blend_fast(void* dest, uint32_t color, uint32_t alpha, uint32_t count_pixels) {
    uint32_t* pixels = (uint32_t*)dest;
    for (uint32_t i = 0; i < count_pixels; i++) {
        pixels[i] = vbe_mix_color(color, pixels[i], (int)alpha);
    }
}

static void vbe_draw_glyph_solid_32(int x, int y, const unsigned char* glyph, uint32_t color) {
    int start_col = 0;
    int end_col = 8;
    int start_row = 0;
    int end_row = 8;

    if (x < 0) start_col = -x;
    if (y < 0) start_row = -y;
    if (x + end_col > (int)current_target_width) end_col = (int)current_target_width - x;
    if (y + end_row > (int)mode_info->height) end_row = (int)mode_info->height - y;
    if (start_col >= end_col || start_row >= end_row) return;

    for (int row = start_row; row < end_row; row++) {
        uint32_t* dest = (uint32_t*)(current_target + ((y + row) * current_target_width + x + start_col) * 4U);
        unsigned char bits = glyph[row];
        for (int col = start_col; col < end_col; col++) {
            if ((bits & (1U << (7 - col))) != 0U) {
                dest[col - start_col] = color;
            }
        }
    }
}

unsigned char vbe_font[256][8] = {
    [0] = {0},
    ['0'] = {0x3C, 0x66, 0x6E, 0x76, 0x66, 0x66, 0x3C, 0x00},
    ['1'] = {0x18, 0x38, 0x18, 0x18, 0x18, 0x18, 0x3C, 0x00},
    ['2'] = {0x3C, 0x66, 0x06, 0x0C, 0x18, 0x30, 0x7E, 0x00},
    ['3'] = {0x3C, 0x66, 0x06, 0x1C, 0x06, 0x66, 0x3C, 0x00},
    ['4'] = {0x0C, 0x1C, 0x3C, 0x6C, 0x7E, 0x0C, 0x0C, 0x00},
    ['5'] = {0x7E, 0x60, 0x7C, 0x06, 0x06, 0x66, 0x3C, 0x00},
    ['6'] = {0x3C, 0x66, 0x60, 0x7C, 0x66, 0x66, 0x3C, 0x00},
    ['7'] = {0x7E, 0x06, 0x0C, 0x18, 0x30, 0x30, 0x30, 0x00},
    ['8'] = {0x3C, 0x66, 0x66, 0x3C, 0x66, 0x66, 0x3C, 0x00},
    ['9'] = {0x3C, 0x66, 0x66, 0x3E, 0x06, 0x66, 0x3C, 0x00},
    ['A'] = {0x18, 0x3C, 0x66, 0x66, 0x7E, 0x66, 0x66, 0x00},
    ['B'] = {0x7C, 0x66, 0x66, 0x7C, 0x66, 0x66, 0x7C, 0x00},
    ['C'] = {0x3C, 0x66, 0x60, 0x60, 0x60, 0x66, 0x3C, 0x00},
    ['D'] = {0x78, 0x6C, 0x66, 0x66, 0x66, 0x6C, 0x78, 0x00},
    ['E'] = {0x7E, 0x60, 0x60, 0x78, 0x60, 0x60, 0x7E, 0x00},
    ['F'] = {0x7E, 0x60, 0x60, 0x78, 0x60, 0x60, 0x60, 0x00},
    ['G'] = {0x3C, 0x66, 0x60, 0x6E, 0x66, 0x66, 0x3C, 0x00},
    ['H'] = {0x66, 0x66, 0x66, 0x7E, 0x66, 0x66, 0x66, 0x00},
    ['I'] = {0x3C, 0x18, 0x18, 0x18, 0x18, 0x18, 0x3C, 0x00},
    ['J'] = {0x1E, 0x0C, 0x0C, 0x0C, 0x0C, 0x6C, 0x38, 0x00},
    ['K'] = {0x66, 0x6C, 0x78, 0x70, 0x78, 0x6C, 0x66, 0x00},
    ['L'] = {0x60, 0x60, 0x60, 0x60, 0x60, 0x60, 0x7E, 0x00},
    ['M'] = {0x63, 0x77, 0x7F, 0x6B, 0x63, 0x63, 0x63, 0x00},
    ['N'] = {0x66, 0x76, 0x7E, 0x7E, 0x7E, 0x6E, 0x66, 0x00},
    ['O'] = {0x3C, 0x66, 0x66, 0x66, 0x66, 0x66, 0x3C, 0x00},
    ['P'] = {0x7C, 0x66, 0x66, 0x7C, 0x60, 0x60, 0x60, 0x00},
    ['Q'] = {0x3C, 0x66, 0x66, 0x66, 0x6E, 0x3C, 0x0E, 0x00},
    ['R'] = {0x7C, 0x66, 0x66, 0x7C, 0x78, 0x6C, 0x66, 0x00},
    ['S'] = {0x3C, 0x66, 0x30, 0x18, 0x0C, 0x66, 0x3C, 0x00},
    ['T'] = {0x7E, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x00},
    ['U'] = {0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x3C, 0x00},
    ['V'] = {0x66, 0x66, 0x66, 0x66, 0x66, 0x3C, 0x18, 0x00},
    ['W'] = {0x63, 0x63, 0x63, 0x6B, 0x7F, 0x77, 0x63, 0x00},
    ['X'] = {0x66, 0x66, 0x3C, 0x18, 0x3C, 0x66, 0x66, 0x00},
    ['Y'] = {0x66, 0x66, 0x66, 0x3C, 0x18, 0x18, 0x18, 0x00},
    ['Z'] = {0x7E, 0x06, 0x0C, 0x18, 0x30, 0x60, 0x7E, 0x00},
    ['a'] = {0x00, 0x00, 0x3C, 0x06, 0x3E, 0x66, 0x3B, 0x00},
    ['b'] = {0x60, 0x60, 0x7C, 0x66, 0x66, 0x66, 0x7C, 0x00},
    ['c'] = {0x00, 0x00, 0x3C, 0x60, 0x60, 0x66, 0x3C, 0x00},
    ['d'] = {0x06, 0x06, 0x3E, 0x66, 0x66, 0x66, 0x3E, 0x00},
    ['e'] = {0x00, 0x00, 0x3C, 0x66, 0x7E, 0x60, 0x3C, 0x00},
    ['f'] = {0x1C, 0x36, 0x30, 0x7C, 0x30, 0x30, 0x30, 0x00},
    ['g'] = {0x00, 0x00, 0x3E, 0x66, 0x66, 0x3E, 0x06, 0x3C},
    ['h'] = {0x60, 0x60, 0x7C, 0x66, 0x66, 0x66, 0x66, 0x00},
    ['i'] = {0x18, 0x00, 0x38, 0x18, 0x18, 0x18, 0x3C, 0x00},
    ['j'] = {0x06, 0x00, 0x06, 0x06, 0x06, 0x06, 0x66, 0x3C},
    ['k'] = {0x60, 0x60, 0x66, 0x6C, 0x78, 0x6C, 0x66, 0x00},
    ['l'] = {0x38, 0x18, 0x18, 0x18, 0x18, 0x18, 0x3C, 0x00},
    ['m'] = {0x00, 0x00, 0x6B, 0x7F, 0x7F, 0x6B, 0x63, 0x00},
    ['n'] = {0x00, 0x00, 0x7C, 0x66, 0x66, 0x66, 0x66, 0x00},
    ['o'] = {0x00, 0x00, 0x3C, 0x66, 0x66, 0x66, 0x3C, 0x00},
    ['p'] = {0x00, 0x00, 0x7C, 0x66, 0x66, 0x7C, 0x60, 0x60},
    ['q'] = {0x00, 0x00, 0x3E, 0x66, 0x66, 0x3E, 0x06, 0x06},
    ['r'] = {0x00, 0x00, 0x7C, 0x66, 0x60, 0x60, 0x60, 0x00},
    ['s'] = {0x00, 0x00, 0x3E, 0x60, 0x3C, 0x06, 0x7C, 0x00},
    ['t'] = {0x18, 0x18, 0x7E, 0x18, 0x18, 0x18, 0x0E, 0x00},
    ['u'] = {0x00, 0x00, 0x66, 0x66, 0x66, 0x66, 0x3E, 0x00},
    ['v'] = {0x00, 0x00, 0x66, 0x66, 0x66, 0x3C, 0x18, 0x00},
    ['w'] = {0x00, 0x00, 0x63, 0x6B, 0x7F, 0x7F, 0x36, 0x00},
    ['x'] = {0x00, 0x00, 0x66, 0x3C, 0x18, 0x3C, 0x66, 0x00},
    ['y'] = {0x00, 0x00, 0x66, 0x66, 0x66, 0x3E, 0x06, 0x3C},
    ['z'] = {0x00, 0x00, 0x7E, 0x0C, 0x18, 0x30, 0x7E, 0x00},
    [' '] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    ['!'] = {0x18, 0x18, 0x18, 0x18, 0x18, 0x00, 0x18, 0x00},
    ['"'] = {0x36, 0x36, 0x24, 0x00, 0x00, 0x00, 0x00, 0x00},
    ['#'] = {0x36, 0x36, 0x7F, 0x36, 0x7F, 0x36, 0x36, 0x00},
    ['$'] = {0x18, 0x3E, 0x60, 0x3C, 0x06, 0x7C, 0x18, 0x00},
    ['%'] = {0x62, 0x64, 0x08, 0x10, 0x26, 0x46, 0x00, 0x00},
    ['&'] = {0x30, 0x48, 0x30, 0x4A, 0x44, 0x3A, 0x00, 0x00},
    ['\''] = {0x18, 0x18, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00},
    ['('] = {0x0C, 0x18, 0x30, 0x30, 0x30, 0x18, 0x0C, 0x00},
    [')'] = {0x30, 0x18, 0x0C, 0x0C, 0x0C, 0x18, 0x30, 0x00},
    ['*'] = {0x00, 0x66, 0x3C, 0x7E, 0x3C, 0x66, 0x00, 0x00},
    ['+'] = {0x00, 0x18, 0x18, 0x7E, 0x18, 0x18, 0x00, 0x00},
    [','] = {0x00, 0x00, 0x00, 0x00, 0x18, 0x18, 0x10, 0x20},
    ['-'] = {0x00, 0x00, 0x00, 0x7E, 0x00, 0x00, 0x00, 0x00},
    [':'] = {0x00, 0x18, 0x18, 0x00, 0x00, 0x18, 0x18, 0x00},
    [';'] = {0x00, 0x18, 0x18, 0x00, 0x18, 0x18, 0x10, 0x20},
    ['<'] = {0x0C, 0x18, 0x30, 0x60, 0x30, 0x18, 0x0C, 0x00},
    ['='] = {0x00, 0x00, 0x7E, 0x00, 0x7E, 0x00, 0x00, 0x00},
    ['>'] = {0x30, 0x18, 0x0C, 0x06, 0x0C, 0x18, 0x30, 0x00},
    ['?'] = {0x3C, 0x66, 0x06, 0x0C, 0x18, 0x00, 0x18, 0x00},
    ['@'] = {0x3C, 0x42, 0x5A, 0x5E, 0x5C, 0x40, 0x3C, 0x00},
    ['['] = {0x3C, 0x30, 0x30, 0x30, 0x30, 0x30, 0x3C, 0x00},
    ['\\'] = {0x00, 0x60, 0x30, 0x18, 0x0C, 0x06, 0x00, 0x00},
    [']'] = {0x3C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x3C, 0x00},
    ['^'] = {0x18, 0x3C, 0x66, 0x42, 0x00, 0x00, 0x00, 0x00},
    ['_'] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7E, 0x00},
    ['`'] = {0x18, 0x18, 0x0C, 0x00, 0x00, 0x00, 0x00, 0x00},
    ['{'] = {0x0E, 0x18, 0x18, 0x70, 0x18, 0x18, 0x0E, 0x00},
    ['|'] = {0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x00},
    ['}'] = {0x70, 0x18, 0x18, 0x0E, 0x18, 0x18, 0x70, 0x00},
    ['~'] = {0x32, 0x4C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    ['/'] = {0x00, 0x06, 0x0C, 0x18, 0x30, 0x60, 0x00, 0x00},
    ['.'] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x18, 0x00},
};

enum {
    GLYPH_C_CEDILLA_UPPER = 256,
    GLYPH_G_BREVE_UPPER,
    GLYPH_I_DOTTED_UPPER,
    GLYPH_O_UMLAUT_UPPER,
    GLYPH_S_CEDILLA_UPPER,
    GLYPH_U_UMLAUT_UPPER,
    GLYPH_C_CEDILLA_LOWER,
    GLYPH_G_BREVE_LOWER,
    GLYPH_DOTLESS_I_LOWER,
    GLYPH_O_UMLAUT_LOWER,
    GLYPH_S_CEDILLA_LOWER,
    GLYPH_U_UMLAUT_LOWER
};

static unsigned char glyph_c_cedilla_upper[8] = {0x3C, 0x66, 0x60, 0x60, 0x60, 0x66, 0x3C, 0x18};
static unsigned char glyph_g_breve_upper[8]   = {0x1C, 0x00, 0x3C, 0x66, 0x60, 0x6E, 0x66, 0x3C};
static unsigned char glyph_i_dotted_upper[8]  = {0x18, 0x00, 0x3C, 0x18, 0x18, 0x18, 0x18, 0x3C};
static unsigned char glyph_o_umlaut_upper[8]  = {0x66, 0x00, 0x3C, 0x66, 0x66, 0x66, 0x66, 0x3C};
static unsigned char glyph_s_cedilla_upper[8] = {0x3C, 0x66, 0x30, 0x18, 0x0C, 0x66, 0x3C, 0x18};
static unsigned char glyph_u_umlaut_upper[8]  = {0x66, 0x00, 0x66, 0x66, 0x66, 0x66, 0x66, 0x3C};
static unsigned char glyph_c_cedilla_lower[8] = {0x00, 0x00, 0x3C, 0x60, 0x60, 0x66, 0x3C, 0x18};
static unsigned char glyph_g_breve_lower[8]   = {0x1C, 0x00, 0x3E, 0x66, 0x66, 0x3E, 0x06, 0x3C};
static unsigned char glyph_dotless_i_lower[8] = {0x00, 0x00, 0x38, 0x18, 0x18, 0x18, 0x18, 0x3C};
static unsigned char glyph_o_umlaut_lower[8]  = {0x66, 0x00, 0x3C, 0x66, 0x66, 0x66, 0x66, 0x3C};
static unsigned char glyph_s_cedilla_lower[8] = {0x00, 0x00, 0x3E, 0x60, 0x3C, 0x06, 0x7C, 0x18};
static unsigned char glyph_u_umlaut_lower[8]  = {0x66, 0x00, 0x66, 0x66, 0x66, 0x66, 0x66, 0x3E};

static unsigned char* vbe_get_glyph_bitmap(uint16_t glyph) {
    switch (glyph) {
        case GLYPH_C_CEDILLA_UPPER: return glyph_c_cedilla_upper;
        case GLYPH_G_BREVE_UPPER: return glyph_g_breve_upper;
        case GLYPH_I_DOTTED_UPPER: return glyph_i_dotted_upper;
        case GLYPH_O_UMLAUT_UPPER: return glyph_o_umlaut_upper;
        case GLYPH_S_CEDILLA_UPPER: return glyph_s_cedilla_upper;
        case GLYPH_U_UMLAUT_UPPER: return glyph_u_umlaut_upper;
        case GLYPH_C_CEDILLA_LOWER: return glyph_c_cedilla_lower;
        case GLYPH_G_BREVE_LOWER: return glyph_g_breve_lower;
        case GLYPH_DOTLESS_I_LOWER: return glyph_dotless_i_lower;
        case GLYPH_O_UMLAUT_LOWER: return glyph_o_umlaut_lower;
        case GLYPH_S_CEDILLA_LOWER: return glyph_s_cedilla_lower;
        case GLYPH_U_UMLAUT_LOWER: return glyph_u_umlaut_lower;
        default: return vbe_font[glyph & 0xFF];
    }
}

static uint16_t vbe_map_codepoint(uint32_t cp) {
    switch (cp) {
        case 0x00C7: return GLYPH_C_CEDILLA_UPPER;
        case 0x011E: return GLYPH_G_BREVE_UPPER;
        case 0x0130: return GLYPH_I_DOTTED_UPPER;
        case 0x00D6: return GLYPH_O_UMLAUT_UPPER;
        case 0x015E: return GLYPH_S_CEDILLA_UPPER;
        case 0x00DC: return GLYPH_U_UMLAUT_UPPER;
        case 0x00E7: return GLYPH_C_CEDILLA_LOWER;
        case 0x011F: return GLYPH_G_BREVE_LOWER;
        case 0x0131: return GLYPH_DOTLESS_I_LOWER;
        case 0x00F6: return GLYPH_O_UMLAUT_LOWER;
        case 0x015F: return GLYPH_S_CEDILLA_LOWER;
        case 0x00FC: return GLYPH_U_UMLAUT_LOWER;
        default:
            if (cp < 256) return (uint16_t)cp;
            return '?';
    }
}

static uint16_t vbe_utf8_next_glyph(const char** s) {
    const unsigned char* p = (const unsigned char*)*s;
    uint32_t cp;
    if (*p == 0) return 0;
    if (*p < 0x80) {
        (*s)++;
        return (uint16_t)(*p);
    }
    if ((p[0] & 0xE0) == 0xC0 && p[1] != 0) {
        cp = ((uint32_t)(p[0] & 0x1F) << 6) | (uint32_t)(p[1] & 0x3F);
        *s += 2;
        return vbe_map_codepoint(cp);
    }
    if ((p[0] & 0xF0) == 0xE0 && p[1] != 0 && p[2] != 0) {
        cp = ((uint32_t)(p[0] & 0x0F) << 12) | ((uint32_t)(p[1] & 0x3F) << 6) | (uint32_t)(p[2] & 0x3F);
        *s += 3;
        return vbe_map_codepoint(cp);
    }
    (*s)++;
    return '?';
}

void vbe_draw_char(int x, int y, char c, uint32_t color) {
    vbe_draw_char_hd(x, y, c, color, 1);
}

void vbe_draw_int(int x, int y, int num, uint32_t color) {
    char buf[16];
    int pos = 0;
    unsigned n = num < 0 ? 0U - (unsigned)num : (unsigned)num;
    if (num == 0) buf[pos++] = '0';
    else {
        if (num < 0) { vbe_draw_string(x, y, "-", color); x += 8; }
        while (n > 0) { buf[pos++] = (char)((n % 10) + '0'); n /= 10; }
    }
    for (int i = pos - 1; i >= 0; i--) {
        vbe_draw_mono(x, y-4, buf[i], color);
        x += 9;
    }
}

uint16_t mouse_cursor_bitmap[12] = {
    0b110000000000, 0b111000000000, 0b111100000000, 0b111110000000,
    0b111111000000, 0b111111100000, 0b111111110000, 0b111111111000,
    0b111111111100, 0b111111000000, 0b110111000000, 0b100011000000
};
uint16_t folder_icon_bitmap[16] = {
    0b0111100000000000, 0b1111110000000000, 0b1111111111111110, 0b1111111111111110,
    0b1100000000000010, 0b1100000000000010, 0b1100000000000010, 0b1100000000000010,
    0b1100000000000010, 0b1100000000000010, 0b1100000000000010, 0b1100000000000010,
    0b1111111111111110, 0b1111111111111110, 0b0000000000000000, 0b0000000000000000
};
uint16_t file_icon_bitmap[16] = {
    0b0011111111110000, 0b0011111111111000, 0b0011111111111100, 0b0011111100111110,
    0b0011111100011110, 0b0011111100001110, 0b0011111111111110, 0b0011111111111110,
    0b0011111111111110, 0b0011111111111110, 0b0011111111111110, 0b0011111111111110,
    0b0011111111111110, 0b0011111111111110, 0b0000000000000000, 0b0000000000000000
};
uint16_t pc_icon_bitmap[16] = {
    0b1111111111111111, 0b1111111111111111, 0b1100000000000011, 0b1100000000000011,
    0b1100001111000011, 0b1100001111000011, 0b1100000000000011, 0b1100000000000011,
    0b1111111111111111, 0b1111111111111111, 0b0000001111000000, 0b0000001111000000,
    0b0001111111111000, 0b0001111111111000, 0b0000000000000000, 0b0000000000000000
};
uint16_t snake_icon_bitmap[16] = {
    0b0111110000000000, 0b1111111000000000, 0b1100011000000000, 0b1100011000000000,
    0b1111111000001110, 0b0111110000011111, 0b0000000000110011, 0b0000001111110011,
    0b0000011111100011, 0b0000110000000111, 0b0001110000001110, 0b0001110000011100,
    0b0000111111111000, 0b0000011111100000, 0b0000000000000000, 0b0000000000000000
};

void* vbe_get_backbuffer() { return backbuffer; }

static void present_pixels(uint8_t* dst, uint8_t* src, uint32_t bytes) {
    if (LIVE_BOOT && LIVE_INFO->rgb) {
        for (uint32_t i = 0; i < bytes; i += 4) {
            dst[i] = src[i+2];
            dst[i+1] = src[i+1];
            dst[i+2] = src[i];
            dst[i+3] = 0;
        }
    } else vbe_memcpy_fast(dst, src, bytes);
}

void vbe_update() {
    uint8_t* frontbuffer = vbe_frontbuffer();

    if (!frontbuffer) return;
    uint32_t bpp_bytes = mode_info->bpp / 8;
    uint32_t row_size = mode_info->width * bpp_bytes;
    if (mode_info->pitch == row_size) {
        present_pixels(frontbuffer, backbuffer, mode_info->width * mode_info->height * bpp_bytes);
    } else {
        for(uint32_t y = 0; y < mode_info->height; y++) {
            present_pixels(frontbuffer + y * mode_info->pitch, backbuffer + y * row_size, row_size);
        }
    }
}

void wait_vsync() {
    if (LIVE_BOOT) return;
    for (unsigned i = 0; i < 65536 && (inb(0x3DA) & 8); i++) {}
    for (unsigned i = 0; i < 65536 && !(inb(0x3DA) & 8); i++) {}
}

void init_vbe() {
    size_t framebuffer_size;
    if (LIVE_BOOT) {
        backbuffer = (uint8_t*)LIVE_INFO->surfaces;
        wallpaper_buffer = backbuffer + LIVE_SURFACE_SIZE;
        window_buffer = wallpaper_buffer + LIVE_SURFACE_SIZE;
        composition_buffer = window_buffer + LIVE_SURFACE_SIZE;
    }

    framebuffer = 0;
    serial_write("[vbe] mode w=");
    serial_write_hex32(mode_info->width);
    serial_write(" h=");
    serial_write_hex32(mode_info->height);
    serial_write(" pitch=");
    serial_write_hex32(mode_info->pitch);
    serial_write(" bpp=");
    serial_write_hex32(mode_info->bpp);
    serial_write(" fb=");
    serial_write_hex32(mode_info->framebuffer);
    serial_write_char('\n');
    uintptr_t base = LIVE_BOOT ? LIVE_INFO->framebuffer : mode_info->framebuffer;
    if (base && mode_info->width != 0 && mode_info->height != 0 && mode_info->pitch != 0) {
        framebuffer_size = (size_t)mode_info->pitch * (size_t)mode_info->height;
#ifdef __x86_64__
        if (framebuffer_size < 8U*1024*1024) framebuffer_size = 8U*1024*1024;
#endif
        framebuffer = (uint8_t*)paging_map_physical(base, framebuffer_size,
                                                    PAGING_FLAG_WRITE | PAGING_FLAG_CACHE_DISABLE);
    }
    display_driver_init(base,LIVE_BOOT,LIVE_BOOT && LIVE_INFO->rgb);
    current_target = backbuffer;
    current_target_width = mode_info->width;
    vbe_draw_wallpaper();
    vbe_update();
}

const char* const mode_names[DISPLAY_MODES]={"1024 x 768","1280 x 1024","1600 x 900","1920 x 1080"};
static const int widths[DISPLAY_MODES]={1024,1280,1600,1920};
static const int heights[DISPLAY_MODES]={768,1024,900,1080};
int display_choice=1,display_preview,display_error;
static int previous_mode=1;
static uint32_t preview_start;
extern window_t windows[MAX_WINDOWS];
extern int window_count;

static int set_mode(int index) {
    if (index<0 || index>=DISPLAY_MODES) return 0;
    int w=widths[index],h=heights[index];
    if (w==mode_info->width && h==mode_info->height) return 1;
    if (!display_driver_mode(w,h,mode_info->bpp,mode_info->width,mode_info->height)) return 0;
    mode_info->width=w;
    mode_info->height=h;
    mode_info->pitch=w*(mode_info->bpp/8);
    current_target_width=w;
    wallpaper_init=0;
    vbe_draw_wallpaper();
    for (int i=0;i<window_count;i++) {
        window_t* win=&windows[i];
        if (win->w>w) win->w=w;
        if (win->h>h-ui_bottom()-STATUS_HEIGHT) win->h=h-ui_bottom()-STATUS_HEIGHT;
        if (win->x+win->w>w) win->x=w-win->w;
        if (win->y+win->h>h-ui_bottom()) win->y=h-ui_bottom()-win->h;
        if (win->x<0) win->x=0;
        if (win->y<STATUS_HEIGHT) win->y=STATUS_HEIGHT;
    }
    if (get_mouse_x()>=w || get_mouse_y()>=h) mouse_absolute(w/2,h/2,0);
    gui_needs_redraw=1;
    return 1;
}

void display_save(void) {
    char data[]={'A','2','0'+(display_preview?previous_mode:display_choice),'0'+ui_classic,'0'+ui_opaque,'0'+ui_widget,'0'+ui_motion,'0'+ui_light,'0'+ui_quiet,0};
    display_error=fs_write_file("/system/display.cfg",data)!=0 ? 2 : 0;
}

void display_preferences_init(void) {
    for (int i=0; i<DISPLAY_MODES; i++)
        if (widths[i]==mode_info->width && heights[i]==mode_info->height) display_choice=i;
    char data[12]={0};
    if (fs_read_file("/system/display.cfg",data,sizeof(data)) || (strlen(data)!=5 && strlen(data)!=9) ||
        data[0]!='A' || data[1]!='2') return;
    ui_classic=data[3]=='1';
    ui_opaque=data[4]=='1';
    if (strlen(data)==9) {
        ui_widget=data[5]=='1';
        ui_motion=data[6]=='1';
        ui_light=data[7]=='1';
        ui_quiet=data[8]=='1';
    }
    if (set_mode(data[2]-'0')) display_choice=data[2]-'0';
}

void display_choose(int index) {
    if (display_preview || index==display_choice) return;
    display_error=0;
    if (!set_mode(index)) { display_error=1; return; }
    previous_mode=display_choice;
    display_choice=index;
    preview_start=timer_ticks;
    display_preview=15;
}

void display_confirm(int keep) {
    if (!display_preview) return;
    display_preview=0;
    if (keep) { display_save(); ui_notify(display_error?"Kaydedilemedi":"Ekran ayarı kaydedildi"); }
    else if (set_mode(previous_mode)) display_choice=previous_mode;
    else display_error=1;
    gui_needs_redraw=1;
}

void display_preferences_tick(void) {
    if (!display_preview) return;
    unsigned elapsed=(timer_ticks-preview_start)/100;
    if (elapsed>=15) display_confirm(0);
    else display_preview=15-elapsed;
}

void vbe_set_target(uint8_t* buffer, uint32_t width) {
    current_target = buffer;
    current_target_width = width;
}

void vbe_put_pixel_to(uint8_t* buffer, uint32_t buf_width, int x, int y, uint32_t color) {
    if (x < 0 || (uint32_t)x >= buf_width || y < 0 || (uint32_t)y >= mode_info->height) return;
    uint32_t bpp_bytes = mode_info->bpp / 8;
    int offset = (y * buf_width + x) * bpp_bytes;
    if (mode_info->bpp == 32) {
        *(uint32_t*)(buffer + offset) = color;
    } else if (mode_info->bpp == 24) {
        buffer[offset]     = (color) & 0xFF;
        buffer[offset + 1] = (color >> 8) & 0xFF;
        buffer[offset + 2] = (color >> 16) & 0xFF;
    } else if (mode_info->bpp == 16) {
        uint16_t r = (color >> 16) & 0xFF;
        uint16_t g = (color >> 8) & 0xFF;
        uint16_t b = color & 0xFF;
        *(uint16_t*)(buffer + offset) = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
    }
}

uint32_t vbe_get_pixel(int x, int y) {
    if (x < 0 || (uint32_t)x >= current_target_width || y < 0 || (uint32_t)y >= mode_info->height) return 0;
    uint32_t bpp_bytes = mode_info->bpp / 8;
    int offset = (y * current_target_width + x) * bpp_bytes;
    if (mode_info->bpp == 32) {
        return *(uint32_t*)(current_target + offset);
    } else if (mode_info->bpp == 24) {
        return (current_target[offset + 2] << 16) | (current_target[offset + 1] << 8) | current_target[offset];
    } else if (mode_info->bpp == 16) {
        uint16_t c = *(uint16_t*)(current_target + offset);
        uint32_t r = ((c >> 11) & 0x1F) << 3;
        uint32_t g = ((c >> 5) & 0x3F) << 2;
        uint32_t b = (c & 0x1F) << 3;
        return (r << 16) | (g << 8) | b;
    }
    return 0;
}

uint32_t vbe_mix_color(uint32_t c1, uint32_t c2, int alpha) {
    if (alpha >= 255) return c1;
    if (alpha <= 0) return c2;
    uint32_t rb1 = c1 & 0xFF00FF;
    uint32_t g1  = c1 & 0x00FF00;
    uint32_t rb2 = c2 & 0xFF00FF;
    uint32_t g2  = c2 & 0x00FF00;

    uint32_t rb = ((rb1 * alpha + rb2 * (256 - alpha)) >> 8) & 0xFF00FF;
    uint32_t g  = ((g1 * alpha + g2 * (256 - alpha)) >> 8) & 0x00FF00;
    
    return rb | g;
}

void vbe_put_pixel_alpha(int x, int y, uint32_t color, int alpha) {
    if (alpha >= 255) { vbe_put_pixel(x, y, color); return; }
    if (alpha <= 0) return;
    uint32_t old_color = vbe_get_pixel(x, y);
    vbe_put_pixel(x, y, vbe_mix_color(color, old_color, alpha));
}

// Anti-Aliased Circle Edge Helper (Linear Falloff)
static int get_aa_alpha(int dx, int dy, int r, int base_alpha) {
    int r2 = r * r;
    int d2 = dx * dx + dy * dy;
    if (d2 <= (r - 1) * (r - 1)) return base_alpha;
    if (d2 > r * r) return 0;
    int diff_r2 = r * r - (r - 1) * (r - 1);
    if (diff_r2 <= 0) return base_alpha;
    int dist_pct = (r2 - d2) * 255 / diff_r2;
    return (base_alpha * dist_pct) >> 8;
}

void vbe_put_pixel(int x, int y, uint32_t color) {
    vbe_put_pixel_to(current_target, current_target_width, x, y, color);
}

void vbe_draw_wallpaper() {
    uint32_t bpp_bytes = mode_info->bpp / 8;
    uint32_t screen_size = mode_info->width * mode_info->height * bpp_bytes;
    if (!wallpaper_init) {
        vbe_set_target(wallpaper_buffer, mode_info->width);
        draw_desktop_background();
        vbe_set_target(backbuffer, mode_info->width);
        wallpaper_init = 1;
    }
    vbe_memcpy_fast(backbuffer, wallpaper_buffer, screen_size);
}

void vbe_draw_cursor(int x, int y) {
    if (mode_info->bpp == 32) {
        int start_x = x < 0 ? 0 : x;
        int start_y = y < 0 ? 0 : y;
        int end_x = x + 12;
        int end_y = y + 12;

        if (end_x > (int)current_target_width) end_x = (int)current_target_width;
        if (end_y > (int)mode_info->height) end_y = (int)mode_info->height;
        if (start_x >= end_x || start_y >= end_y) return;

        for (int row = start_y; row < end_y; row++) {
            int cursor_row = row - y;
            uint16_t bits = mouse_cursor_bitmap[cursor_row];
            uint32_t* dest = (uint32_t*)(current_target + (row * current_target_width + start_x) * 4U);
            for (int col = start_x; col < end_x; col++) {
                int cursor_col = col - x;
                if ((bits & (1U << (11 - cursor_col))) != 0U) {
                    dest[col - start_x] = 0xFFFFFF;
                }
            }
        }
        return;
    }

    for (int i = 0; i < 12; i++) {
        for (int j = 0; j < 12; j++) {
            if (mouse_cursor_bitmap[i] & (1 << (11 - j))) vbe_put_pixel(x + j, y + i, 0xFFFFFF);
        }
    }
}

void vbe_clear(uint32_t color) {
    vbe_fill_rect(0, 0, mode_info->width, mode_info->height, color);
}

void vbe_draw_char_hd(int x, int y, char c, uint32_t color, int scale) {
    unsigned char* glyph = vbe_get_glyph_bitmap((uint8_t)c);
    if (scale <= 1) {
        if (mode_info->bpp == 32) {
            vbe_draw_glyph_solid_32(x, y, glyph, color);
            return;
        }
        for (int row = 0; row < 8; row++) {
            for (int col = 0; col < 8; col++) {
                if (glyph[row] & (1 << (7 - col))) vbe_put_pixel_alpha(x + col, y + row, color, 255);
            }
        }
        return;
    }

    for (int row = 0; row < 8 * scale; row++) {
        for (int col = 0; col < 8 * scale; col++) {
            int ox = col / scale;
            int oy = row / scale;
            
            if (glyph[oy] & (1 << (7 - ox))) {
                int fx = col % scale;
                int fy = row % scale;
                int edge_dist = 0;
                
                if (fx == 0 || fx == scale-1 || fy == 0 || fy == scale-1) edge_dist = 160;
                else edge_dist = 255;
                
                vbe_put_pixel_alpha(x + col, y + row, color, edge_dist);
            }
        }
    }
}

static void vbe_draw_glyph_hd(int x, int y, uint16_t glyph_id, uint32_t color, int scale) {
    unsigned char* glyph = vbe_get_glyph_bitmap(glyph_id);
    if (scale <= 1) {
        if (mode_info->bpp == 32) {
            vbe_draw_glyph_solid_32(x, y, glyph, color);
            return;
        }
        for (int row = 0; row < 8; row++) {
            for (int col = 0; col < 8; col++) {
                if (glyph[row] & (1 << (7 - col))) vbe_put_pixel_alpha(x + col, y + row, color, 255);
            }
        }
        return;
    }
    for (int row = 0; row < 8 * scale; row++) {
        for (int col = 0; col < 8 * scale; col++) {
            int ox = col / scale;
            int oy = row / scale;
            if (glyph[oy] & (1 << (7 - ox))) {
                int fx = col % scale;
                int fy = row % scale;
                int edge_dist = (fx == 0 || fx == scale - 1 || fy == 0 || fy == scale - 1) ? 160 : 255;
                vbe_put_pixel_alpha(x + col, y + row, color, edge_dist);
            }
        }
    }
}

void vbe_draw_string_hd(int x, int y, const char* s, uint32_t color, int scale) {
    int cur_x = x;
    while (*s) {
        uint16_t glyph = vbe_utf8_next_glyph(&s);
        if (glyph == 0) break;
        vbe_draw_glyph_hd(cur_x, y, glyph, color, scale);
        cur_x += 8 * scale + 2;
    }
}

static unsigned glyph_index(uint16_t glyph) {
    if (glyph >= 256 && glyph < 268) return 95 + glyph - 256;
    return glyph >= 32 && glyph <= 126 ? glyph - 32 : '?' - 32;
}

static void draw_mask(int x, int y, const uint8_t* mask, int w, int h, uint32_t color) {
    for (int row = 0; row < h; row++)
        for (int col = 0; col < w; col++) {
            uint8_t alpha = *mask++;
            if (alpha) vbe_put_pixel_alpha(x + col, y + row, color, alpha);
        }
}

void vbe_draw_mono(int x, int y, uint16_t glyph, uint32_t color) {
    draw_mask(x, y, ui_mono + glyph_index(glyph) * 9 * 18, 9, 18, color);
}

static int text_width(const char* s) {
    int width = 0;
    while (*s) width += ui_sans_advance[glyph_index(vbe_utf8_next_glyph(&s))];
    return width;
}

static int draw_label(int x, int y, const char* s, uint32_t color, int limit) {
    int offset = 0;
    while (*s) {
        unsigned n = glyph_index(vbe_utf8_next_glyph(&s));
        if (offset + ui_sans_advance[n] > limit) break;
        draw_mask(x + offset, y - 5, ui_sans + n * 19 * 20, 19, 20, color);
        offset += ui_sans_advance[n];
    }
    return offset;
}

void vbe_draw_string(int x, int y, const char* s, uint32_t color) {
    draw_label(x, y, s, color, (int)current_target_width - x);
}

static void draw_logo(int x, int y, int size) {
    int width=size>52?96:size==52?52:32;
    const uint8_t* data=width==96?ui_logo_96:width==52?ui_logo_52:ui_logo_32;
    for (int j=0;j<size;j++) for (int i=0;i<size;i++) {
        const uint8_t* p=data+4*((j*width/size)*width+i*width/size);
        if (p[3]) vbe_put_pixel_alpha(x+i,y+j,(p[0]<<16)|(p[1]<<8)|p[2],p[3]);
    }
}

static int contour_height(const uint16_t* points, int x, int width) {
    int t = x * 65536 / width;
    int i = t >> 8;
    return points[i] + ((points[i+1] - points[i]) * (t & 255) >> 8);
}

/* Read into the unused composition surface at boot, then interpolate once. */
static uint8_t tiles[320*512];
#ifdef ATAK_CUSTOM_WALLPAPER
static int load_wallpaper(int w, int h) {
    uint8_t* pixels = composition_buffer;
    for (int i = 0; i < 1920; i++)
        if (storage_read_sector(2080 + i, pixels + i*512) != 0) return 0;
    if (!(pixels[0] | pixels[1] | pixels[2])) return 0;
    for (int y = 0; y < h; y++) {
        int v = y*511*256/h, b = v & 255;
        for (int x = 0; x < w; x++) {
            int u = x*639*256/w, a = u & 255;
            const uint8_t* p = pixels + ((v >> 8)*640 + (u >> 8))*3;
            uint32_t color = 0;
            for (int c = 0; c < 3; c++, p++) {
                int top = p[0]*(256-a) + p[3]*a;
                int bottom = p[1920]*(256-a) + p[1923]*a;
                color = (color << 8) | ((top*(256-b) + bottom*b) >> 16);
            }
            vbe_put_pixel(x,y,color);
        }
    }
    return 1;
}

#endif

/* Shade each fold once at native resolution. No floating point in the kernel. */
static void draw_desktop_background(void) {
    int w = mode_info->width, h = mode_info->height;
    /* The original contour artwork is the default for 2.0. */
    for (int i=0;i<320;i++)
        if (storage_read_sector(1200+i,tiles+i*512)!=0) break;
#ifdef ATAK_CUSTOM_WALLPAPER
    if (load_wallpaper(w,h)) return;
#endif
    const uint16_t* contours[] = { contour_0, contour_1, contour_2, contour_3 };
    const uint32_t shades[] = { 0x103968, 0x09244D, 0x0A2041, 0x061225 };
    const uint32_t rims[] = { 0x73DFFF, 0x358FCF, 0x2D6AB5, 0x397BAA };
    for (int x = 0; x < w; x++) {
        int edge[4];
        for (int i = 0; i < 4; i++) edge[i] = contour_height(contours[i], x, w);
        int u = x * 1024 / w;
        int dx = u - 620;
        for (int y = 0; y < h; y++) {
            int t = y * 4096 / h;
            int dy = t / 4 - 445;
            int glow = 196 - (dx*dx + dy*dy) / 1400;
            uint32_t color = vbe_mix_color(UI_DESKTOP_GLOW, UI_DESKTOP_TOP, glow);
            for (int i = 0; i < 4; i++) {
                int d = t - edge[i];
                int brightness = 65 + ((i & 1) ? 1024-u : u) * 160 / 1024;
                if (d < 0) {
                    color = vbe_mix_color(rims[i], color, brightness * 180 / (260-d));
                } else {
                    color = vbe_mix_color(rims[i], shades[i], brightness * 90 / (125+d));
                    if (d < 8) color = vbe_mix_color(UI_ACCENT_ALT, color, (8-d)*18);
                }
            }
            vbe_put_pixel(x, y, color);
        }
    }
    int center = (h - BAR_HEIGHT)*39/100;
    draw_logo(w/2 - 48, center - 74, 96);
    draw_mask(w/2 - 90, center + 22, ui_wordmark, 180, 52, 0xf1f7ff);
}

void vbe_render_mouse(int x, int y) { vbe_draw_cursor(x, y); }

void vbe_render_mouse_direct(int x, int y) {
    uint8_t* frontbuffer = vbe_frontbuffer();
    uint8_t* old_target = current_target;
    uint32_t old_width = current_target_width;

    if (!frontbuffer) return;
    current_target = frontbuffer;
    current_target_width = mode_info->width;
    vbe_draw_cursor(x, y);
    current_target = old_target;
    current_target_width = old_width;
}
void vbe_copy_to_buffer(void* source) {
    uint32_t size = mode_info->width * mode_info->height * (mode_info->bpp / 8);
    vbe_memcpy_fast(backbuffer, source, size);
}

#define COLOR_GLASS_BG     UI_SURFACE_1
#define COLOR_GLASS_BORDER UI_BORDER_SOFT
#define COLOR_ACCENT       UI_ACCENT
#define COLOR_ACCENT_GLOW  UI_ACCENT_ALT
#define COLOR_TITLEBAR     UI_SURFACE_2
#define COLOR_TEXT         UI_TEXT
#define COLOR_TEXT_DIM     UI_TEXT_MUTED
#define WINDOW_CLIENT_INSET_X 8
#define WINDOW_CLIENT_TOP 40
#define WINDOW_CLIENT_BOTTOM 8

static void ui_draw_panel_flat(int x, int y, int w, int h, int radius, uint32_t fill, int fill_alpha, uint32_t border, int border_alpha) {
    vbe_draw_rounded_rect(x, y, w, h, radius, border, border_alpha);
    vbe_draw_rounded_rect(x+1, y+1, w-2, h-2, radius-1, fill, fill_alpha);
}

static void ui_draw_panel(int x, int y, int w, int h, int radius, uint32_t fill, int fill_alpha, uint32_t border, int border_alpha) {
    vbe_draw_shadow(x, y, w, h, radius);
    ui_draw_panel_flat(x,y,w,h,radius,fill,fill_alpha,border,border_alpha);
}

static void ui_draw_chip(int x, int y, int w, int h, uint32_t fill, uint32_t text, const char* label) {
    vbe_draw_rounded_rect(x, y, w, h, UI_RADIUS_SM, fill, 220);
    if (label) {
        int inset = (w - text_width(label)) / 2;
        if (inset < 2) inset = 2;
        draw_label(x + inset, y + h / 2 - 5, label, text, w - 2);
    }
}

static void ui_draw_app_toolbar(int x, int y, int w, const char* app_name, const char* meta) {
    (void)app_name;
    (void)meta;
    vbe_fill_rect_alpha(x, y + 24, w, 1, UI_BORDER_SOFT, 255);
}

static void ui_draw_modal(void) {
    int sw = (int)mode_info->width;
    int sh = (int)mode_info->height;
    int w = 320;
    int h = 140;
    int x = (sw - w) / 2;
    int y = (sh - h) / 2;
    if (user_explorer_state.modal_mode == USER_EXPLORER_MODAL_NONE) return;
    vbe_fill_rect_alpha(0, 0, sw, sh, 0x02060A, 110);
    ui_draw_panel(x, y, w, h, UI_RADIUS_LG, UI_SURFACE_1, 250, UI_BORDER_STRONG, 255);
    if (user_explorer_state.modal_mode == USER_EXPLORER_MODAL_RENAME) {
        vbe_draw_string(x + 20, y + 20, "Yeniden adlandır", UI_TEXT);
        vbe_draw_string(x + 20, y + 38, "Yeni adı yazıp Enter tuşuna basın.", UI_TEXT_MUTED);
        vbe_fill_rect_alpha(x + 20, y + 60, w - 40, 28, UI_SURFACE_0, 255);
        vbe_draw_rect(x + 20, y + 60, w - 40, 28, UI_BORDER_SOFT);
        draw_label(x+28, y+69, user_explorer_state.modal_input, UI_TEXT, w-56);
        ui_draw_chip(x + w - 136, y + h - 32, 50, 18, UI_SURFACE_2, UI_TEXT_MUTED, "Esc");
        ui_draw_chip(x + w - 78, y + h - 32, 54, 18, UI_ACCENT_DEEP, UI_TEXT, "Enter");
    } else if (user_explorer_state.modal_mode == USER_EXPLORER_MODAL_DELETE) {
        int permanent=user_explorer_state.current_dir==fs_find_node(FS_TRASH);
        vbe_draw_string(x + 20, y + 20, permanent?"Kalıcı olarak sil":"Çöp Sepeti", UI_DANGER);
        vbe_draw_string(x + 20, y + 42, permanent?"Bu işlem geri alınamaz.":"Öğe sepete taşınsın mı?", UI_TEXT);
        if (user_explorer_state.selected_idx >= 0 && dir_cache[user_explorer_state.selected_idx].flags != 0) {
            draw_label(x+20, y+60, dir_cache[user_explorer_state.selected_idx].name, UI_TEXT_MUTED, w-40);
        }
        ui_draw_chip(x + w - 136, y + h - 32, 50, 18, UI_SURFACE_2, UI_TEXT_MUTED, "Esc");
        if (user_explorer_state.modal_input_len<0)
            draw_label(x+20,y+82,"Ad çakışması veya korumalı öğe",UI_WARNING,w-40);
        ui_draw_chip(x + w - 78, y + h - 32, 54, 18, UI_DANGER, UI_TEXT, permanent?"Sil":"Taşı");
    }
}

void vbe_get_window_client_rect(window_t* win, int* out_x, int* out_y, int* out_w, int* out_h) {
    if (!win) return;
    if (out_x) *out_x = win->x + WINDOW_CLIENT_INSET_X;
    if (out_y) *out_y = win->y + WINDOW_CLIENT_TOP;
    if (out_w) *out_w = win->w - WINDOW_CLIENT_INSET_X * 2;
    if (out_h) *out_h = win->h - WINDOW_CLIENT_TOP - WINDOW_CLIENT_BOTTOM;
}


void vbe_blit_window(window_t* win, uint8_t* win_buf, int is_focused) {
    if (!win) return;
    
    int x = win->x;
    int y = win->y;
    int w = win->w;
    int h = win->h;

    vbe_draw_shadow(x, y, w, h, UI_RADIUS_LG);
    vbe_draw_rounded_rect(x, y, w, h, UI_RADIUS_LG, COLOR_GLASS_BG, 228);

    uint32_t title = is_focused ? UI_SURFACE_2 : UI_SURFACE_1;
    vbe_draw_rounded_rect(x, y, w, 40, UI_RADIUS_LG, title, 255);
    vbe_fill_rect(x, y+18, w, 22, title);
    vbe_fill_rect(x, y+38, w, 1, is_focused ? UI_BORDER_STRONG : UI_BORDER_SOFT);
    draw_label(x+16,y+15,win->title,UI_TEXT,w-112);
    const uint32_t colors[]={0xff6059,0xffbd35,0x28c840};
    int hover=is_focused ? ui_window_action(win,get_mouse_x(),get_mouse_y()) : UI_NONE;
    for (int i=0;i<UI_CONTROLS;i++) {
        int cx=ui_control_x(x+w,i), cy=y+20;
        int enabled=i!=UI_ZOOM || ui_resizable(win->type);
        uint32_t ink=0x262633;
        vbe_draw_rounded_rect(cx-8,cy-8,16,16,8,enabled?colors[i]:UI_TEXT_SUBTLE,enabled?255:105);
        if (!enabled || hover!=i) continue;
        if (i==UI_CLOSE) {
            for (int j=-3;j<=3;j++) {
                vbe_fill_rect(cx+j-1,cy+j-1,2,2,ink);
                vbe_fill_rect(cx+j-1,cy-j-1,2,2,ink);
            }
        } else if (i==UI_MINIMIZE) vbe_fill_rect(cx-4,cy-1,8,2,ink);
        else vbe_draw_rect(cx-4,cy-4,8,8,ink);
    }

    if (win_buf) {
        uint32_t bpp = mode_info->bpp / 8;
        int screen_w = mode_info->width;
        int screen_h = mode_info->height;

        for (int i = WINDOW_CLIENT_TOP; i < h - WINDOW_CLIENT_BOTTOM; i++) {
            int draw_y = y + i;
            if (draw_y < 0 || draw_y >= screen_h) continue;

            int draw_x = x + WINDOW_CLIENT_INSET_X;
            int copy_w = w - WINDOW_CLIENT_INSET_X * 2;
            int src_off_x = WINDOW_CLIENT_INSET_X;

            if (draw_x < 0) {
                copy_w += draw_x;
                src_off_x -= draw_x;
                draw_x = 0;
            }
            if (draw_x + copy_w > screen_w) {
                copy_w = screen_w - draw_x;
            }

            if (copy_w > 0) {
                uint8_t* dest = backbuffer + (draw_y * screen_w + draw_x) * bpp;
                uint8_t* src  = win_buf + (i * w + src_off_x) * bpp;
                vbe_memcpy_fast(dest, src, copy_w * bpp);
            }
        }
    }
}

void vbe_blit_rect(int x, int y, int w, int h, uint8_t* src_buf, uint32_t src_stride) {
    uint8_t* frontbuffer = vbe_frontbuffer();
    uint32_t bpp = mode_info->bpp / 8;

    if (!frontbuffer) return;
    for (int i = 0; i < h; i++) {
        if (y + i < 0 || (uint32_t)(y + i) >= mode_info->height) continue;
        if (x < 0 || (uint32_t)x >= mode_info->width) continue;
        uint32_t draw_w = (x + w > (int)mode_info->width) ? (mode_info->width - x) : w;
        uint8_t* dest = frontbuffer + ((y + i) * mode_info->pitch + x * bpp);
        uint8_t* src  = src_buf + ((y + i) * src_stride + x) * bpp;
        present_pixels(dest, src, draw_w * bpp);
    }
}

void vbe_fill_rect(int x, int y, int w, int h, uint32_t color) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)current_target_width) w = current_target_width - x;
    if (y + h > (int)mode_info->height) h = mode_info->height - y;
    if (w <= 0 || h <= 0) return;

    uint32_t bpp = mode_info->bpp / 8;
    for (int i = 0; i < h; i++) {
        uint8_t* p = current_target + ((y + i) * current_target_width + x) * bpp;
        if (bpp == 4) {
            vbe_memset_fast(p, color, (uint32_t)(w * 4));
        } else {
            for (int j = 0; j < w; j++) {
                p[j * 3]     = color & 0xFF;
                p[j * 3 + 1] = (color >> 8) & 0xFF;
                p[j * 3 + 2] = (color >> 16) & 0xFF;
            }
        }
    }
}

void vbe_fill_rect_alpha(int x, int y, int w, int h, uint32_t color, int alpha) {
    if (alpha <= 0) return;
    if (alpha >= 255) { vbe_fill_rect(x, y, w, h, color); return; }
    
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)current_target_width) w = current_target_width - x;
    if (y + h > (int)mode_info->height) h = mode_info->height - y;
    if (w <= 0 || h <= 0) return;

    uint32_t bpp = mode_info->bpp / 8;
    for (int i = 0; i < h; i++) {
        uint8_t* p = current_target + ((y + i) * current_target_width + x) * bpp;
        if (bpp == 4) {
            vbe_alpha_blend_fast(p, color, (uint32_t)alpha, (uint32_t)w);
        } else {
            for (int j = 0; j < w; j++) {
                uint32_t old = (p[2] << 16) | (p[1] << 8) | p[0];
                uint32_t mixed = vbe_mix_color(color, old, alpha);
                p[0] = mixed & 0xFF; p[1] = (mixed >> 8) & 0xFF; p[2] = (mixed >> 16) & 0xFF; 
                p += 3;
            }
        }
    }
}

void vbe_draw_rounded_rect(int x, int y, int w, int h, int r, uint32_t color, int alpha) {
    if (r <= 0) { vbe_fill_rect_alpha(x, y, w, h, color, alpha); return; }

    vbe_fill_rect_alpha(x + r, y, w - 2 * r, h, color, alpha);
    vbe_fill_rect_alpha(x, y + r, r, h - 2 * r, color, alpha);
    vbe_fill_rect_alpha(x + w - r, y + r, r, h - 2 * r, color, alpha);

    for (int i = 0; i < r; i++) {
        for (int j = 0; j < r; j++) {
            vbe_put_pixel_alpha(x + j, y + i, color, get_aa_alpha(r - j, r - i, r, alpha)); // TL
            vbe_put_pixel_alpha(x + w - r + j, y + i, color, get_aa_alpha(j + 1, r - i, r, alpha)); // TR
            vbe_put_pixel_alpha(x + j, y + h - r + i, color, get_aa_alpha(r - j, i + 1, r, alpha)); // BL
            vbe_put_pixel_alpha(x + w - r + j, y + h - r + i, color, get_aa_alpha(j + 1, i + 1, r, alpha)); // BR
        }
    }
}

void vbe_draw_shadow(int x, int y, int w, int h, int r) {
    for (int spread = 9; spread >= 1; spread -= 4)
        vbe_draw_rounded_rect(x-spread, y+6-spread, w+2*spread, h+2*spread,
                              r+spread, 0x010917, 34);
}

static void draw_tile(int app,int x,int y,int size) {
    int radius=(app==WIN_TYPE_PUSULA || app==APP_COUNT)?0:size*28/100;
    for (int j=0;j<size;j++) for (int i=0;i<size;i++) {
        int dx=i<radius ? radius-i : i>=size-radius ? i-size+radius+1 : 0;
        int dy=j<radius ? radius-j : j>=size-radius ? j-size+radius+1 : 0;
        int d=dx*dx+dy*dy-radius*radius;
        if (radius && d>=radius*2) continue;
        const uint8_t* p=tiles+((app*64+((2*j+1)*32)/size)*64+((2*i+1)*32)/size)*4;
        vbe_put_pixel_alpha(x+i,y+j,(p[0]<<16)|(p[1]<<8)|p[2],d<=0?p[3]:255-d*127/radius);
    }
    if (app==WIN_TYPE_CALENDAR && size>=30)
        vbe_draw_int(x+size/2-(get_day()<10?4:9),y+size*3/5-4,get_day(),UI_TEXT_DARK);
}

#include "shell.inc"
#include "tools.inc"

static void draw_tray(int hover) {
    int w = mode_info->width, h = mode_info->height;
    ui_rect_t clock = ui_bar_item(w, h, UI_CLOCK);
    ui_rect_t net = ui_bar_item(w, h, UI_NETWORK);
    if (hover == UI_NETWORK || hover == UI_CLOCK) {
        ui_rect_t r = hover == UI_CLOCK ? clock : net;
        vbe_draw_rounded_rect(r.x, r.y, r.w, r.h, 9, UI_SURFACE_2, 255);
    }
    int ready = net_is_configured();
    int x = net.x + 10, y = net.y + 12;
    vbe_draw_rounded_rect(x, y, 22, 15, 3, UI_TEXT_MUTED, 255);
    vbe_fill_rect(x+2, y+2, 18, 11, UI_TASKBAR_BG);
    vbe_fill_rect(x+10, y+15, 2, 4, UI_TEXT_MUTED);
    vbe_fill_rect(x+5, y+19, 12, 2, UI_TEXT_MUTED);
    vbe_draw_rounded_rect(x+15, y+9, 10, 10, 5, UI_TASKBAR_BG, 255);
    vbe_draw_rounded_rect(x+17, y+11, 6, 6, 3, ready ? UI_SUCCESS : UI_WARNING, 255);
    if (hover == UI_NETWORK) {
        const char* label = ready ? "Ağ bağlantısı etkin" : "Ağ bağlantısı yok";
        ui_draw_chip(w-210, h-BAR_HEIGHT-42, 194, 32, UI_SURFACE_1, UI_TEXT, label);
    }
    char time[] = "00:00";
    char date[] = "00.00.2000";
    int values[] = {get_hour(), get_minute(), get_day(), get_month(), get_year()%100};
    char* digits[] = {time, time+3, date, date+3, date+8};
    for (int i = 0; i < 5; i++) {
        digits[i][0] = '0' + values[i]/10;
        digits[i][1] = '0' + values[i]%10;
    }
    vbe_draw_string(clock.x + (clock.w-text_width(time))/2, clock.y+7, time, UI_TEXT);
    vbe_draw_string(clock.x + (clock.w-text_width(date))/2, clock.y+26, date, UI_TEXT_MUTED);
}

static void draw_taskbar(window_t* list, int count, int active, int menu, int hover) {
    int w = mode_info->width, h = mode_info->height;
    int y = h - BAR_HEIGHT;
    vbe_fill_rect_gradient(0, y, w, BAR_HEIGHT, UI_TASKBAR_MID, UI_TASKBAR_BG, 1);
    vbe_fill_rect(0, y, w, 1, UI_TASKBAR_EDGE);
    ui_rect_t start = ui_bar_item(w, h, UI_START);
    vbe_draw_rounded_rect(start.x, start.y, start.w, start.h, 10,
                          menu ? UI_ACCENT_DEEP : hover == UI_START ? UI_SURFACE_3 : UI_SURFACE_2, 255);
    draw_logo(start.x+9, start.y+6, 32);
    vbe_draw_string(start.x+42, start.y+17, "Atak OS A2", UI_TEXT);
    for (int i = 0; i < 4; i++)
        vbe_fill_rect(start.x+130+i, start.y+(menu ? 23-i : 20+i), 8-2*i, 1, UI_ACCENT_ALT);
    vbe_fill_rect(163, y+16, 1, 28, UI_BORDER_STRONG);
    for (int i = 0; i < APP_COUNT; i++) {
        ui_rect_t r = ui_bar_item(w, h, i);
        int running = 0, focused = 0;
        for (int j = 0; j < count; j++) {
            if (ui_here(&list[j]) && (int)list[j].type == i && list[j].visible) {
                running = 1;
                focused = j == active && !list[j].minimized;
            }
        }
        if (focused || hover == i)
            vbe_draw_rounded_rect(r.x, r.y, r.w, r.h, 10, focused ? UI_ACCENT_DEEP : UI_SURFACE_2, 255);
        int size=r.w<36?r.w:36;
        draw_tile(i,r.x+(r.w-size)/2,r.y+(44-size)/2,size);
        if (running) vbe_draw_rounded_rect(r.x+(focused?11:19), h-6, focused?26:10, 3, 1,
                                          focused ? UI_ACCENT_ALT : UI_TEXT_MUTED, 255);
        if (!menu && hover == i)
            ui_draw_chip(r.x-32, y-42, 112, 32, UI_SURFACE_1, UI_TEXT, app_names[i]);
    }
    draw_tray(hover);
}

void vbe_fill_rect_gradient(int x, int y, int w, int h, uint32_t c1, uint32_t c2, int vertical) {
    (void)vertical;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)current_target_width) w = current_target_width - x;
    if (y + h > (int)mode_info->height) h = mode_info->height - y;
    if (w <= 0 || h <= 0) return;

    if (mode_info->bpp == 32) {
        for (int i = 0; i < h; i++) {
            int ratio = (i * 255) / h;
            uint32_t color = vbe_mix_color(c2, c1, ratio);
            uint32_t* row = (uint32_t*)(current_target + ((y + i) * current_target_width + x) * 4U);
            vbe_memset_fast(row, color, (uint32_t)(w * 4));
        }
        return;
    }

    for (int i = 0; i < h; i++) {
        int ratio = (i * 255) / h;
        uint32_t color = vbe_mix_color(c2, c1, ratio);
        vbe_fill_rect(x, y + i, w, 1, color);
    }
}


void vbe_draw_vector_folder(int x, int y, int selected) {
    uint32_t base_col = selected ? UI_ACCENT : UI_FOLDER;
    
    vbe_draw_rounded_rect(x, y+6, 36, 25, 4, 0xD7923D, 255);
    vbe_draw_rounded_rect(x, y+2, 16, 10, 3, 0xEEAB4D, 255);
    vbe_draw_rounded_rect(x+3, y+9, 30, 17, 2, UI_FILE, 255);
    vbe_draw_rounded_rect(x, y+12, 36, 20, 4, base_col, 255);
    vbe_fill_rect_alpha(x+3, y+12, 30, 1, 0xFFFFFF, 125);
}

void vbe_draw_vector_file(int x, int y, int selected) {
    uint32_t base_col = selected ? UI_ACCENT_ALT : UI_FILE;
    vbe_draw_rounded_rect(x + 4, y, 28, 36, 2, base_col, 255);
    vbe_fill_rect(x + 24, y, 8, 8, UI_TEXT_MUTED);
    for (int i = 0; i < 4; i++) {
        vbe_fill_rect_alpha(x + 10, y + 14 + i * 5, 16, 1, UI_TEXT_DARK, 40);
    }
}

void vbe_draw_vector_pc(int x, int y) {
    vbe_draw_rounded_rect(x-2,y,40,28,5,0xD5EDFF,255);
    vbe_fill_rect_gradient(x+1,y+3,34,22,0x46C9FF,0x1557B1,1);
    vbe_fill_rect(x+15,y+28,6,5,UI_TEXT_MUTED);
    vbe_draw_rounded_rect(x+7,y+33,22,3,1,UI_TEXT,255);
}

void vbe_draw_vector_snake(int x, int y) {
    vbe_draw_rounded_rect(x+1,y+1,34,34,10,0x0A655C,255);
    vbe_draw_rounded_rect(x+6,y+8,24,20,8,UI_SUCCESS,255);
    for (int i = 0; i < 2; i++) {
        vbe_draw_rounded_rect(x+11+i*9,y+13,5,6,2,UI_SURFACE_0,255);
        vbe_put_pixel(x+12+i*9, y+14, UI_TEXT);
    }
    vbe_fill_rect(x+17,y+25,2,6,UI_DANGER);
}

void vbe_draw_vector_terminal(int x, int y) {
    vbe_draw_rounded_rect(x,y+3,36,29,6,UI_ACCENT_ALT,255);
    vbe_draw_rounded_rect(x+2,y+5,32,25,4,UI_SURFACE_0,255);
    for (int i = 0; i < 6; i++) {
        vbe_fill_rect(x+8+i,y+12+i,3,2,UI_SUCCESS);
        vbe_fill_rect(x+8+i,y+22-i,3,2,UI_SUCCESS);
    }
    vbe_fill_rect(x+18,y+22,9,2,UI_TEXT);
}

void vbe_draw_icon(int x, int y, int type, const char* label, int selected) {
    if (selected) {
        vbe_draw_rounded_rect(x-42,y-12,120,92,18,0xb8e6ff,104);
        vbe_draw_rounded_rect(x-41,y-11,118,90,17,0x155687,164);
        y-=2;
    }
    
    if (type == 0) vbe_draw_vector_folder(x, y, selected);
    else if (type == 2) vbe_draw_vector_pc(x, y);
    else if (type == 3) draw_tile(WIN_TYPE_SNAKE,x-4,y-6,44);
    else if (type == 6) draw_tile(WIN_TYPE_EXPLORER,x-4,y-6,44);
    else if (type == 7) draw_tile(APP_COUNT,x-5,y-7,46);
    else if (type == 4 || type == 5) draw_tile(type==4 ? WIN_TYPE_TERMINAL : WIN_TYPE_PUSULA,x-4,y-6,44);
    else vbe_draw_vector_file(x, y, selected);

    if (selected) vbe_draw_rounded_rect(x-5,y-7,46,46,13,0xbcefff,52);
    int width = text_width(label);
    if (width > 106) width = 106;
    vbe_draw_rounded_rect(x+10-width/2,y+42,width+16,25,12,selected?0x0d456b:0x08162c,selected?240:160);
    draw_label(x+18-width/2, y+49, label, 0xf1f7ff, width);
}
#include "fs.h"
extern disk_fs_node_t dir_cache[MAX_FILES];

static int ui_count_children(int parent_idx) {
    int count = 0;
    for (int i = 0; i < MAX_FILES; i++) {
        if (dir_cache[i].flags != 0 && dir_cache[i].parent_index == parent_idx) count++;
    }
    return count;
}

static void ui_build_path_for_dir(int dir_idx, char* out, int out_len) {
    int chain[16];
    int count = 0;
    if (!out || out_len <= 0) return;
    if (dir_idx < 0) {
        if (out_len >= 2) {
            out[0] = '/';
            out[1] = '\0';
        }
        return;
    }
    while (dir_idx >= 0 && count < 16) {
        chain[count++] = dir_idx;
        dir_idx = dir_cache[dir_idx].parent_index;
    }
    int pos = 0;
    out[pos++] = '/';
    for (int i = count - 1; i >= 0 && pos < out_len - 1; i--) {
        for (int j = 0; dir_cache[chain[i]].name[j] != '\0' && pos < out_len - 1; j++) {
            out[pos++] = dir_cache[chain[i]].name[j];
        }
        if (i > 0 && pos < out_len - 1) out[pos++] = '/';
    }
    out[pos] = '\0';
}

static void ui_draw_list_card(int x, int y, int w, int h, int type, const char* name, int size, int selected) {
    uint32_t fill = selected ? UI_ACCENT_DEEP : ((type == 2) ? UI_SURFACE_2 : UI_SURFACE_1);
    uint32_t border = selected ? UI_ACCENT_ALT : UI_BORDER_SOFT;
    ui_draw_panel_flat(x, y, w, h, UI_RADIUS_MD, fill, 235, border, 255);
    if (selected) vbe_fill_rect_alpha(x + 1, y + 1, 3, h - 2, UI_ACCENT_ALT, 255);
    if (type == 2) vbe_draw_vector_folder(x + 10, y + 8, selected);
    else vbe_draw_vector_file(x + 10, y + 6, selected);
    draw_label(x + 56, y + 10, name, UI_TEXT, w - 80);
    if (type == 2) {
        vbe_draw_string(x + 56, y + 28, "Klasör", selected ? UI_TEXT : UI_TEXT_MUTED);
    } else {
        vbe_draw_string(x + 56, y + 28, "Dosya", selected ? UI_TEXT : UI_TEXT_MUTED);
        vbe_draw_int(x + w - 102, y + 28, size, selected ? UI_TEXT : UI_ACCENT_ALT);
        vbe_draw_string(x + w - 28, y + 28, "B", selected ? UI_TEXT_MUTED : UI_TEXT_SUBTLE);
    }
}

void vbe_draw_explorer_content(int x, int y, int w, int h, int current_dir) {
    int sidebar_w = 136;
    int content_x = x + sidebar_w + 14;
    int content_w = w - sidebar_w - 26;
    int panel_y = y;
    int panel_h = h;
    int toolbar_y = panel_y + 8;
    int list_y = panel_y + 48;
    int item_count = ui_count_children(current_dir);
    int content_h = panel_h;

    ui_draw_panel_flat(x, panel_y, sidebar_w, panel_h, UI_RADIUS_MD, UI_SURFACE_1, 235, UI_BORDER_SOFT, 255);
    vbe_draw_string(x + 14, panel_y + 16, "Konumlar", UI_TEXT_SUBTLE);
    ui_draw_chip(x + 12, panel_y + 34, 110, 22, current_dir == -1 ? UI_ACCENT_DEEP : UI_SURFACE_2, UI_TEXT, "Kök dizin");
    ui_draw_chip(x + 12, panel_y + 62, 110, 22, UI_SURFACE_2, UI_TEXT, "Masaüstü");
    ui_draw_chip(x + 12, panel_y + 90, 110, 22, UI_SURFACE_2, UI_TEXT, "Ev dizini");
    vbe_fill_rect_alpha(x + 12, panel_y + 128, 110, 1, UI_BORDER_SOFT, 255);
    vbe_draw_string(x + 14, panel_y + 144, "Öğe", UI_TEXT_SUBTLE);
    vbe_draw_int(x + 88, panel_y + 144, item_count, UI_ACCENT_ALT);
    vbe_draw_string(x + 14, panel_y + panel_h - 44, "Seçim", UI_TEXT_SUBTLE);
    if (user_explorer_state.selected_idx >= 0 && dir_cache[user_explorer_state.selected_idx].flags != 0) {
        draw_label(x+14, panel_y+panel_h-28, dir_cache[user_explorer_state.selected_idx].name, UI_TEXT, 112);
    } else {
        vbe_draw_string(x + 14, panel_y + panel_h - 28, "Seçim yok", UI_TEXT_MUTED);
    }

    ui_draw_panel_flat(content_x, panel_y, content_w, panel_h, UI_RADIUS_MD, UI_SURFACE_1, 235, UI_BORDER_SOFT, 255);
    ui_draw_chip(content_x + 12, toolbar_y, 46, 20, UI_SURFACE_2, UI_TEXT, "Geri");
    ui_draw_chip(content_x + 66, toolbar_y, 38, 20, UI_SURFACE_2, UI_TEXT, "Üst");
    int trash=current_dir>=0 && current_dir==fs_find_node(FS_TRASH);
    ui_draw_chip(x+12,panel_y+222,110,32,trash?UI_ACCENT_DEEP:UI_SURFACE_2,UI_TEXT,"Çöp Sepeti");
    if (trash) ui_draw_chip(content_x+112,toolbar_y,162,20,UI_ACCENT_DEEP,UI_TEXT,"Geri yükle");
    else {
    ui_draw_chip(content_x + 112, toolbar_y, 70, 20, UI_SURFACE_2, UI_TEXT_MUTED, "Dosya +");
    ui_draw_chip(content_x + 190, toolbar_y, 84, 20, UI_SURFACE_2, UI_TEXT_MUTED, "Klasör +");
    }
    ui_draw_chip(content_x + 282, toolbar_y, 60, 20, UI_SURFACE_2, UI_TEXT_MUTED, "Ad ver");
    ui_draw_chip(content_x + 350, toolbar_y, 54, 20, UI_SURFACE_2, UI_DANGER, "Sil");
    ui_draw_chip(content_x + content_w - 76, toolbar_y, 60, 20, UI_SURFACE_2, UI_TEXT_MUTED, "Yenile");
    vbe_fill_rect_alpha(content_x + 12, panel_y + 36, content_w - 24, 1, UI_BORDER_SOFT, 255);
    if (item_count == 0) {
        ui_draw_panel_flat(content_x + 18, list_y + 8, content_w - 36, 108, UI_RADIUS_MD, UI_SURFACE_0, 255, UI_BORDER_SOFT, 255);
        vbe_draw_vector_folder(content_x + 36, list_y + 32, 0);
        vbe_draw_string(content_x + 86, list_y + 42, trash?"Çöp Sepeti boş.":"Bu klasör boş.", UI_TEXT);
        vbe_draw_string(content_x + 86, list_y + 60, trash?"Silinen öğeler burada görünür.":"Yeni bir dosya veya klasör oluşturun.", UI_TEXT_MUTED);
        vbe_draw_string(content_x + 86, list_y + 78, "İşlemler için sağ tıklayın.", UI_ACCENT_ALT);
        vbe_fill_rect_alpha(content_x + 12, panel_y + panel_h - 26, content_w - 24, 14, UI_SURFACE_0, 255);
        vbe_draw_string(content_x + 18, panel_y + panel_h - 22, "0 öğe", UI_TEXT_MUTED);
        return;
    }

    ui_draw_chip(x+12,panel_y+178,51,34,UI_SURFACE_2,UI_TEXT,"<");
    ui_draw_chip(x+71,panel_y+178,51,34,UI_SURFACE_2,UI_TEXT,">");
    int row = 0, skip = file_offset;
    for (int i = 0; i < MAX_FILES; i++) {
        if (dir_cache[i].flags != 0 && dir_cache[i].parent_index == current_dir) {
            if (skip-- > 0) continue;
            ui_draw_list_card(content_x + 16, list_y + row * 54, content_w - 32, 44,
                              dir_cache[i].flags, dir_cache[i].name, (int)dir_cache[i].size, user_explorer_state.selected_idx == i);
            row++;
            if (row>=5 || list_y + row * 54 > panel_y + panel_h - 56) break;
        }
    }

    vbe_fill_rect_alpha(content_x + 12, panel_y + content_h - 26, content_w - 24, 14, UI_SURFACE_0, 255);
    vbe_draw_string(content_x + 18, panel_y + content_h - 22, "Hazır", UI_TEXT_MUTED);
    vbe_draw_int(content_x + 72, panel_y + content_h - 22, item_count, UI_ACCENT_ALT);
    vbe_draw_string(content_x + 98, panel_y + content_h - 22, "öğe", UI_TEXT_SUBTLE);
    if (user_explorer_state.selected_idx >= 0 && dir_cache[user_explorer_state.selected_idx].flags != 0) {
        draw_label(content_x + content_w - 160, panel_y + content_h - 22, dir_cache[user_explorer_state.selected_idx].name, UI_TEXT, 144);
    }
}
void vbe_draw_desktop_icons(int desktop_dir) {
    const int types[]={6,3,4,5,7,2};
    const char* labels[]={"Dosyalar","Yılan",app_names[WIN_TYPE_TERMINAL],
                          app_names[WIN_TYPE_PUSULA],"Çöp Sepeti","Bilgisayarım"};
    ui_rect_t cell;
    for (int i=0;i<DESKTOP_SHORTCUTS;i++) {
        cell=ui_desktop_cell(mode_info->height,i);
        vbe_draw_icon(cell.x+46,cell.y+14,types[i],labels[i],ui_hot_icon==i);
    }
    int index = DESKTOP_SHORTCUTS;
    for (int i = 0; i < MAX_FILES; i++) {
        if (!dir_cache[i].flags || dir_cache[i].parent_index != desktop_dir) continue;
        cell = ui_desktop_cell(mode_info->height, index++);
        vbe_draw_icon(cell.x+46, cell.y+14, dir_cache[i].flags == FS_NODE_DIR ? 0 : 1,
                      dir_cache[i].name, ui_hot_icon==index-1);
    }
}

void vbe_draw_rect(int x, int y, int w, int h, uint32_t color) {
    if (w <= 0 || h <= 0) return;
    vbe_fill_rect(x, y, w, 1, color);
    if (h > 1) vbe_fill_rect(x, y + h - 1, w, 1, color);
    if (h > 2) {
        vbe_fill_rect(x, y + 1, 1, h - 2, color);
        if (w > 1) vbe_fill_rect(x + w - 1, y + 1, 1, h - 2, color);
    }
}

uint32_t vbe_get_width()  { return mode_info->width; }
uint32_t vbe_get_height() { return mode_info->height; }
uint32_t vbe_get_bpp()    { return mode_info->bpp; }

void* vbe_get_window_buffer() { return window_buffer; }

void vbe_draw_breadcrumb(int x, int y, int w, int current_dir) {
    char path_buf[128];
    ui_build_path_for_dir(current_dir, path_buf, sizeof(path_buf));
    ui_draw_panel_flat(x, y, w, 28, UI_RADIUS_SM, UI_SURFACE_0, 235, UI_BORDER_SOFT, 255);
    ui_draw_chip(x + 8, y + 4, 44, 20, UI_SURFACE_2, UI_TEXT_MUTED, "Yol");
    draw_label(x + 60, y + 9, current_dir == -1 ? "Bilgisayarım   /" : path_buf, UI_TEXT, w - 70);
}
void vbe_draw_atakpad(int x, int y, int w, int h, const char* title, const char* content) {
    (void)title;
    int text_x = x + 8;
    int text_y = y + 8;
    int text_w = w - 16;
    int text_h = h - 34;
    int line_y = text_y+10, col = 0;
    ui_draw_panel_flat(x,y,w,h,UI_RADIUS_MD,UI_SURFACE_1,255,UI_BORDER_SOFT,255);
    vbe_fill_rect(text_x,text_y,text_w,text_h,UI_SURFACE_0);
    const char* scan=content;
    int rows=1, columns=0;
    while (*scan) {
        uint16_t glyph=vbe_utf8_next_glyph(&scan);
        if (glyph=='\n' || (columns+1)*9>text_w-16) { rows++; columns=0; }
        if (glyph!='\n' && glyph!='\r') columns++;
    }
    line_y-=19*(rows>(text_h-9)/19 ? rows-(text_h-9)/19 : 0);
    while (*content) {
        uint16_t glyph = vbe_utf8_next_glyph(&content);
        if (glyph == '\n' || (col+1)*9 > text_w-16) {
            col = 0;
            line_y += 19;
        }
        if (line_y+18 > text_y+text_h) break;
        if (glyph == '\n' || glyph == '\r') continue;
        if (line_y>=text_y) vbe_draw_mono(text_x+8+col*9,line_y,glyph,UI_TEXT);
        col++;
    }
    if (line_y+18 <= text_y+text_h)
        vbe_fill_rect(text_x+8+col*9,line_y+2,2,15,UI_ACCENT_ALT);
    int status=user_atakpad_state.save_state;
    vbe_draw_string(text_x+6,y+h-18,status==-2?"Dosya çok büyük veya okunamadı":
                    status<0?"Kaydedilemedi":status?"Kaydedildi":"Atak Not",status<0?UI_WARNING:UI_ACCENT_ALT);
    if (text_w>=540) vbe_draw_string(text_x+text_w-330,y+h-18,"Ctrl+P   HTML önizle",UI_ACCENT_ALT);
    vbe_draw_string(text_x+text_w-142,y+h-18,"Ctrl+S   Kaydet",UI_TEXT_MUTED);
}

void vbe_draw_snake_game(int x, int y, int w, int h, int* px, int* py, int len, int ax, int ay, int dead, int score, int best) {
    int toolbar_y = y + 4;
    int board_w = 39 * 9 + 12;
    int board_h = 29 * 9 + 12;
    int board_x = x + (w - board_w) / 2;
    int board_y = y + 34 + ((h - 34 - board_h) > 0 ? (h - 34 - board_h) / 2 : 0);
    int game_over_x = x + (w - 84) / 2;
    int reset_text_x = x + (w - 128) / 2;
    if (board_x < x + 8) board_x = x + 8;
    if (board_y < y + 30) board_y = y + 30;
    ui_draw_app_toolbar(x, y, w, 0, 0);
    ui_draw_panel_flat(x, y, w, h, UI_RADIUS_MD, UI_SURFACE_1, 235, UI_BORDER_SOFT, 255);
    ui_draw_chip(x + 12, toolbar_y + 2, 62, 18, UI_SURFACE_2, UI_SUCCESS, "Puan");
    vbe_draw_int(x + 82, toolbar_y + 7, score, UI_TEXT);
    ui_draw_chip(x + 118, toolbar_y + 2, 52, 18, UI_SURFACE_2, UI_TEXT_MUTED, "Rekor");
    vbe_draw_int(x + 178, toolbar_y + 7, best, UI_TEXT);
    ui_draw_chip(x + w - 70, toolbar_y + 2, 58, 18, UI_SURFACE_2, UI_TEXT_MUTED, "R");
    vbe_fill_rect(board_x, board_y, board_w, board_h, 0x10171F);
    vbe_draw_rect(board_x, board_y, board_w, board_h, UI_BORDER_SOFT);
    if (dead) {
        vbe_draw_string(game_over_x, board_y + 112, "Oyun bitti", UI_DANGER);
        vbe_draw_string(reset_text_x, board_y + 134, "R ile yeniden oyna", UI_TEXT_MUTED);
    } else {
        vbe_fill_rect(board_x + 6 + ax * 9, board_y + 6 + ay * 9, 7, 7, UI_DANGER);
        for (int i = 0; i < len; i++) {
            uint32_t col = (i == 0) ? UI_SUCCESS : 0x37B24D;
            vbe_fill_rect(board_x + 6 + px[i] * 9, board_y + 6 + py[i] * 9, 7, 7, col);
        }
    }
}
/* Animate a live window on the scratch surface. Keep input and tasks running. */
static struct { int shown, running; uint32_t start; } transitions[MAX_WINDOWS];

int ui_animating(void) {
    for (int i=0;i<MAX_WINDOWS;i++) if (transitions[i].running) return 1;
    return 0;
}

static int transition_step(window_t* win) {
    int id=win->type,shown=win->visible && !win->minimized;
    if (!ui_here(win)) {
        transitions[id].shown=transitions[id].running=0;
        return 0;
    }
    if (transitions[id].shown!=shown) {
        transitions[id].shown=shown;
        transitions[id].running=ui_motion;
        transitions[id].start=timer_ticks;
    }
    uint32_t t=timer_ticks-transitions[id].start;
    if (!ui_motion || t>=22) transitions[id].running=0;
    if (!transitions[id].running) return shown?100:0;
    int progress=95-(21-t)*(21-t)*85/441;
    return shown?progress:100-progress;
}

static void scale_window(window_t* win,int phase,uint8_t* src) {
    int stride=mode_info->width, bpp=mode_info->bpp/8;
    ui_rect_t target=ui_bar_item(stride,mode_info->height,win->type);
    int w=target.w+(win->w-target.w)*phase/100;
    int h=target.h+(win->h-target.h)*phase/100;
    int x=target.x+(win->x-target.x)*phase/100;
    int y=target.y+(win->y-target.y)*phase/100;
    for (int j=0;j<h;j++) {
        int sy=win->y+j*win->h/h;
        if (sy<0 || sy>=mode_info->height) continue;
        for (int i=0;i<w;i++) {
            int sx=win->x+i*win->w/w;
            if (sx<0 || sx>=stride) continue;
            uint8_t* p=src+(sy*stride+sx)*bpp;
            vbe_put_pixel(x+i,y+j,(p[2]<<16)|(p[1]<<8)|p[0]);
        }
    }
}

void vbe_compose_scene(window_t* windows, int win_count, int active_win_idx, int start_vis, int desktop_dir, int drag_file_idx, int mx, int my, int ctx_vis, int ctx_x, int ctx_y, const char** ctx_items, int ctx_count, int ctx_sel) {
    uint32_t bpp_bytes = mode_info->bpp / 8;
    uint32_t size = mode_info->width * mode_info->height * bpp_bytes;
    vbe_memcpy_fast(composition_buffer, wallpaper_buffer, size);
    
    uint8_t* old_target = current_target;
    uint32_t old_width = current_target_width;
    vbe_set_target(composition_buffer, mode_info->width);
    vbe_draw_desktop_icons(desktop_dir);
    if (ui_widget) draw_system_widget();

    uint8_t* old_back = backbuffer;
    backbuffer = composition_buffer;

    for (int i = 0; i < win_count; i++) {
        int phase=transition_step(&windows[i]);
        if (!phase) continue;
        if (phase<100) {
            vbe_memcpy_fast(old_back,composition_buffer,size);
            vbe_set_target(old_back,mode_info->width);
            backbuffer=old_back;
        }
        int is_focused = (i == active_win_idx);
        
        switch(windows[i].type) {
            case WIN_TYPE_TERMINAL:
                vbe_blit_window(&windows[i], window_buffer, is_focused);
                break;
            case WIN_TYPE_EXPLORER:
                vbe_blit_window(&windows[i], NULL, is_focused);
                {
                    int cx, cy, cw, ch;
                    vbe_get_window_client_rect(&windows[i], &cx, &cy, &cw, &ch);
                    vbe_draw_breadcrumb(cx, cy, cw, user_explorer_state.current_dir);
                    vbe_draw_explorer_content(cx, cy + 36, cw, ch - 36, user_explorer_state.current_dir);
                }
                break;
            case WIN_TYPE_ATAKPAD:
                vbe_blit_window(&windows[i], NULL, is_focused);
                {
                    int cx, cy, cw, ch;
                    vbe_get_window_client_rect(&windows[i], &cx, &cy, &cw, &ch);
                    vbe_draw_atakpad(cx, cy, cw, ch, windows[i].title, user_atakpad_state.content);
                }
                break;
            case WIN_TYPE_SNAKE:
                vbe_blit_window(&windows[i], NULL, is_focused);
                {
                    int cx, cy, cw, ch;
                    vbe_get_window_client_rect(&windows[i], &cx, &cy, &cw, &ch);
                if (user_snake_running()) {
                    vbe_draw_snake_game(cx, cy, cw, ch,
                                        user_snake_state.px, user_snake_state.py,
                                        user_snake_state.len, user_snake_state.apple_x,
                                        user_snake_state.apple_y, user_snake_state.dead,
                                        user_snake_state.score, user_snake_state.best);
                } else {
                    extern int snk_px[100], snk_py[100], snk_len, apple_x, apple_y, snk_dead, snk_score, snk_best;
                    vbe_draw_snake_game(cx, cy, cw, ch, snk_px, snk_py, snk_len, apple_x, apple_y, snk_dead, snk_score, snk_best);
                }
                }
                break;
            case WIN_TYPE_PUSULA:
            case WIN_TYPE_CALC:
            case WIN_TYPE_CALENDAR:
            case WIN_TYPE_MONITOR:
                vbe_blit_window(&windows[i],NULL,is_focused);
                draw_utility(&windows[i]);
                break;
            case WIN_TYPE_SETTINGS:
                vbe_blit_window(&windows[i], NULL, is_focused);
                {
                    int cx, cy, cw, ch;
                    char time_str[9];
                    char date_str[11];
                    char tz_str[16];
                    int offset = rtc_get_timezone_offset_minutes();
                    vbe_get_window_client_rect(&windows[i], &cx, &cy, &cw, &ch);
                    rtc_format_timezone(tz_str, sizeof(tz_str));

                    time_str[0] = (char)('0' + (get_hour() / 10));
                    time_str[1] = (char)('0' + (get_hour() % 10));
                    time_str[2] = ':';
                    time_str[3] = (char)('0' + (get_minute() / 10));
                    time_str[4] = (char)('0' + (get_minute() % 10));
                    time_str[5] = ':';
                    time_str[6] = (char)('0' + (get_second() / 10));
                    time_str[7] = (char)('0' + (get_second() % 10));
                    time_str[8] = '\0';

                    date_str[0] = '2';
                    date_str[1] = '0';
                    date_str[2] = (char)('0' + ((get_year() / 10) % 10));
                    date_str[3] = (char)('0' + (get_year() % 10));
                    date_str[4] = '-';
                    date_str[5] = (char)('0' + (get_month() / 10));
                    date_str[6] = (char)('0' + (get_month() % 10));
                    date_str[7] = '-';
                    date_str[8] = (char)('0' + (get_day() / 10));
                    date_str[9] = (char)('0' + (get_day() % 10));
                    date_str[10] = '\0';

                    ui_draw_panel_flat(cx, cy, cw, ch, UI_RADIUS_MD, UI_SURFACE_1, 235, UI_BORDER_SOFT, 255);
                    const char* sections[]={"Görünüm","Saat","Bildirimler","Sistem"};
                    for (int t=0;t<4;t++)
                        ui_draw_chip(cx+20+136*t,cy+16,132,36,t==settings_page?UI_ACCENT_DEEP:UI_SURFACE_0,UI_TEXT,sections[t]);
                    if (settings_page==1) {
                    ui_draw_panel_flat(cx + 16, cy + 60 + 12, cw - 32, 80, UI_RADIUS_MD, UI_SURFACE_0, 255, UI_BORDER_SOFT, 255);
                    vbe_draw_string(cx + 28, cy + 60 + 24, "Yerel saat", UI_TEXT_SUBTLE);
                    vbe_draw_string(cx + 28, cy + 60 + 52, time_str, UI_ACCENT_ALT);
                    vbe_draw_string(cx + cw - 164, cy + 60 + 24, "Tarih", UI_TEXT_SUBTLE);
                    vbe_draw_string(cx + cw - 164, cy + 60 + 44, date_str, UI_ACCENT_ALT);
                    ui_draw_chip(cx + cw - 164, cy + 60 + 62, 112, 20, UI_SURFACE_2, UI_TEXT, tz_str);

                    ui_draw_panel_flat(cx + 16, cy + 60 + 104, cw - 32, 162, UI_RADIUS_MD, UI_SURFACE_0, 255, UI_BORDER_SOFT, 255);
                    vbe_draw_string(cx + 28, cy + 60 + 118, "Saat dilimi", UI_TEXT);
                    vbe_draw_string(cx + 28, cy + 60 + 136, "Geçerli", UI_TEXT_SUBTLE);
                    ui_draw_chip(cx + 92, cy + 60 + 130, 112, 22, UI_ACCENT_DEEP, UI_TEXT, tz_str);
                    ui_draw_chip(cx + 216, cy + 60 + 130, 62, 22, UI_SURFACE_2, UI_TEXT, "-30m");
                    ui_draw_chip(cx + 286, cy + 60 + 130, 62, 22, UI_SURFACE_2, UI_TEXT, "+30m");
                    ui_draw_chip(cx + 360, cy + 60 + 130, 126, 22, UI_SURFACE_2, UI_TEXT_MUTED, "Düzenle");

                    vbe_draw_string(cx + 28, cy + 60 + 166, "Hazır dilimler", UI_TEXT_SUBTLE);
                    ui_draw_chip(cx + 24, cy + 60 + 180, 68, 22, offset == -300 ? UI_ACCENT_DEEP : UI_SURFACE_2, UI_TEXT, "UTC-5");
                    ui_draw_chip(cx + 102, cy + 60 + 180, 48, 22, offset == 0 ? UI_ACCENT_DEEP : UI_SURFACE_2, UI_TEXT, "UTC");
                    ui_draw_chip(cx + 160, cy + 60 + 180, 68, 22, offset == 180 ? UI_ACCENT_DEEP : UI_SURFACE_2, UI_TEXT, "UTC+3");
                    ui_draw_chip(cx + 238, cy + 60 + 180, 96, 22, offset == 330 ? UI_ACCENT_DEEP : UI_SURFACE_2, UI_TEXT, "UTC+5:30");
                    ui_draw_chip(cx + 344, cy + 60 + 180, 68, 22, offset == 540 ? UI_ACCENT_DEEP : UI_SURFACE_2, UI_TEXT, "UTC+9");

                    vbe_draw_string(cx + 28, cy + 60 + 220, "Fark", UI_TEXT_SUBTLE);
                    vbe_draw_int(cx + 84, cy + 60 + 220, offset, UI_ACCENT_ALT);
                    vbe_draw_string(cx + 124, cy + 60 + 220, "dk", UI_TEXT_MUTED);
                    vbe_draw_string(cx + 28, cy + 60 + 238, "/system/timezone.cfg", UI_TEXT_MUTED);
                        break;
                    }
                    if (settings_page==2) {
                        ui_draw_chip(cx+24,cy+74,cw-48,40,UI_SURFACE_2,UI_TEXT,ui_quiet?"Rahatsız etme açık":"Rahatsız etme kapalı");
                        for (int n=0;n<6 && notifications[n][0];n++) {
                            ui_draw_panel_flat(cx+24,cy+134+n*50,cw-48,44,12,UI_SURFACE_0,255,UI_BORDER_SOFT,255);
                            draw_label(cx+40,cy+150+n*50,notifications[n],UI_TEXT,cw-84);
                        }
                        break;
                    }
                    if (settings_page==3) {
                        draw_logo(cx+cw/2-48,cy+80,96);
                        draw_mask(cx+cw/2-55,cy+190,ui_brand,204,32,UI_TEXT);
                        ui_draw_chip(cx+40,cy+246,cw-80,40,UI_SURFACE_0,UI_TEXT,"Atak çekirdeği   /   BIOS   /   QEMU");
                        ui_draw_chip(cx+40,cy+306,cw-80,40,UI_ACCENT_DEEP,UI_TEXT,"Sistem İzleyici'yi aç");
                        ui_draw_chip(cx+40,cy+366,cw-80,40,UI_SURFACE_2,UI_TEXT,"Ctrl+J   /   Atak Asistan");
                        break;
                    }
                    const char* keys[]={"Renk teması","Sistem widget'ı","Pencere hareketleri"};
                    const char* values[]={ui_light?"Açık":"Koyu",ui_widget?"Açık":"Kapalı",ui_motion?"Açık":"Kapalı"};
                    for (int n=0;n<3;n++) {
                        int row=cy+74+n*62;
                        ui_draw_panel_flat(cx+16,row,cw-32,56,14,UI_SURFACE_0,255,UI_BORDER_SOFT,255);
                        vbe_draw_string(cx+32,row+22,keys[n],UI_TEXT);
                        ui_draw_chip(cx+cw-160,row+10,128,36,UI_SURFACE_2,UI_ACCENT_ALT,values[n]);
                    }
                    ui_draw_panel_flat(cx+16,cy+276,cw-32,174,14,UI_SURFACE_0,255,UI_BORDER_SOFT,255);
                    vbe_draw_string(cx+30,cy+296,"Ekran ve görünüm",UI_TEXT);
                    vbe_draw_string(cx+cw-160,cy+296,"F11   Tam ekran",UI_ACCENT_ALT);
                    for (int m=0;m<DISPLAY_MODES;m++)
                        ui_draw_chip(cx+28+132*m,cy+322,126,36,m==display_choice?UI_ACCENT_DEEP:UI_SURFACE_2,
                                     m==display_choice?UI_ACCENT_ALT:UI_TEXT,mode_names[m]);
                    if (display_preview) {
                        vbe_draw_string(cx+30,cy+382,"Geri dönüş (sn)",UI_TEXT_MUTED);
                        vbe_draw_int(cx+172,cy+382,display_preview,UI_WARNING);
                        ui_draw_chip(cx+238,cy+370,132,36,UI_SURFACE_2,UI_TEXT,"Geri al");
                        ui_draw_chip(cx+380,cy+370,166,36,UI_ACCENT_DEEP,UI_TEXT,"Değişikliği koru");
                    } else {
                        ui_draw_chip(cx+28,cy+370,258,36,UI_SURFACE_2,UI_TEXT,ui_classic?"Klasik çubuk":"Yüzen Dock");
                        ui_draw_chip(cx+292,cy+370,258,36,UI_SURFACE_2,UI_TEXT,ui_opaque?"Saydamlık kapalı":"Saydamlık açık");
                    }
                    vbe_draw_string(cx+30,cy+424,display_error==1?"Bu görüntü modu desteklenmiyor.":
                        display_error==2?"Tercihler kaydedilemedi.":"Atak OS A2     /     Atak çekirdeği",display_error?UI_WARNING:UI_TEXT_MUTED);
                }
                break;
        }
        window_t* frame=&windows[i];
        if (ui_resizable(frame->type)) {
            for (int j=0;j<3;j++)
                vbe_fill_rect(frame->x+frame->w-15+3*j,frame->y+frame->h-7-3*j,3,3,UI_TEXT_MUTED);
        }
        if (phase<100) {
            backbuffer=composition_buffer;
            vbe_set_target(composition_buffer,mode_info->width);
            scale_window(frame,phase,old_back);
        }
    }

    if (drag_file_idx != -1) {
        vbe_draw_icon(mx - 16, my - 16, 1, "Taşınıyor", 1);
    }

    int hover = ui_hit_test(mode_info->width, mode_info->height, start_vis, mx, my);
    int over_bar=ui_over_bar(mode_info->width,mode_info->height,mx,my);
    if (ui_classic) draw_taskbar(windows,win_count,active_win_idx,start_vis,over_bar?hover:UI_NONE);
    else draw_dock(windows,win_count,active_win_idx,over_bar?hover:UI_NONE);
    if (start_vis==MENU_SYSTEM) draw_system_menu(hover);
    if (start_vis==MENU_RESTART || start_vis==MENU_SHUTDOWN) draw_power_dialog(hover);
    if (start_vis==MENU_APPS) draw_launcher(over_bar?UI_NONE:hover);
    if (start_vis==MENU_CONTROL) draw_controls(over_bar?UI_NONE:hover);
    if (start_vis==MENU_TOOLS) draw_tools();
    if (ctx_vis) vbe_draw_context_menu(ctx_x, ctx_y, ctx_items, ctx_count, ctx_sel);
    if (!ui_quiet && (!start_vis || start_vis==MENU_TOOLS) && timer_ticks-notice_tick<250 && notifications[0][0]) {
        int x=mode_info->width-368,y=mode_info->height-ui_bottom()-56;
        ui_draw_chip(x,y,348,44,UI_SURFACE_1,UI_TEXT,notifications[0]);
    }
    ui_draw_modal();

    
    backbuffer = old_back;
    vbe_set_target(old_target, old_width);
}

void vbe_prepare_frame_from_composition() {
    uint32_t bpp_bytes = mode_info->bpp / 8;
    uint32_t size = mode_info->width * mode_info->height * bpp_bytes;
    vbe_memcpy_fast(backbuffer, composition_buffer, size);
}

void vbe_present_cursor_fast(int old_x, int old_y, int new_x, int new_y) {
    int min_x = old_x < new_x ? old_x : new_x;
    int min_y = old_y < new_y ? old_y : new_y;
    int max_x = old_x > new_x ? old_x : new_x;
    int max_y = old_y > new_y ? old_y : new_y;
    int rect_x = min_x - 1;
    int rect_y = min_y - 1;
    int rect_w = (max_x - min_x) + 14;
    int rect_h = (max_y - min_y) + 14;

    if (rect_x < 0) {
        rect_w += rect_x;
        rect_x = 0;
    }
    if (rect_y < 0) {
        rect_h += rect_y;
        rect_y = 0;
    }
    if (rect_x + rect_w > (int)mode_info->width) rect_w = mode_info->width - rect_x;
    if (rect_y + rect_h > (int)mode_info->height) rect_h = mode_info->height - rect_y;
    if (rect_w <= 0 || rect_h <= 0) return;

    {
        uint32_t bpp = mode_info->bpp / 8;
        for (int row = 0; row < rect_h; row++) {
            uint8_t* dest = backbuffer + ((rect_y + row) * mode_info->width + rect_x) * bpp;
            uint8_t* src = composition_buffer + ((rect_y + row) * mode_info->width + rect_x) * bpp;
            vbe_memcpy_fast(dest, src, rect_w * bpp);
        }
    }

    {
        uint8_t* old_target = current_target;
        uint32_t old_width = current_target_width;
        vbe_set_target(backbuffer, mode_info->width);
        vbe_draw_cursor(new_x, new_y);
        vbe_set_target(old_target, old_width);
    }

    vbe_blit_rect(rect_x, rect_y, rect_w, rect_h, backbuffer, mode_info->width);
}

void vbe_draw_context_menu(int x, int y, const char** items, int count, int selected_idx) {
    int w = 154;
    int h = count * 22 + 8;
    ui_draw_panel(x, y, w, h, UI_RADIUS_MD, UI_SURFACE_1, 246, UI_BORDER_SOFT, 255);
    
    for (int i = 0; i < count; i++) {
        if (i == selected_idx) {
            vbe_draw_rounded_rect(x + 4, y + 4 + i * 22, w - 8, 20, UI_RADIUS_SM, UI_ACCENT_DEEP, 255);
            vbe_draw_string(x + 12, y + 9 + i * 22, items[i], UI_TEXT);
        } else {
            vbe_draw_string(x + 12, y + 9 + i * 22, items[i], UI_TEXT_MUTED);
        }
    }
}
