#include "mouse.h"
#include "vbe.h"
#include "live.h"
#include "serial.h"
#include <stdint.h>
extern void outb(uint16_t port, uint8_t val);
extern uint8_t inb(uint16_t port);
static uint8_t mouse_cycle = 0;
static uint8_t mouse_packet[4];
static volatile int mouse_x = 512;
static volatile int mouse_y = 384;
static volatile int left_button, right_button;
static int absolute_mode;
static volatile int mouse_moved = 0;

void mouse_absolute(int x, int y, int buttons) {
    if (x < 0 || y < 0 || x >= (int)vbe_get_width() || y >= (int)vbe_get_height()) return;
    mouse_x = x;
    mouse_y = y;
    left_button = buttons & 1;
    right_button = buttons & 2;
    mouse_moved = 1;
}

#ifdef __x86_64__
typedef struct { uint32_t value, x, y, wheel; } vm_reply_t;

static vm_reply_t vm_command(uint32_t command, uint32_t argument) {
    vm_reply_t r = {0x564d5868, argument, command, 0x5658};
    __asm__ volatile("inl %%dx, %%eax"
        : "+a"(r.value), "+b"(r.x), "+c"(r.y), "+d"(r.wheel)
        : : "rsi", "rdi", "memory");
    return r;
}

static int vm_pointer_init(void) {
    uint32_t features;
    __asm__ volatile("cpuid" : "=c"(features) : "a"(1) : "rbx", "rdx");
    if (!(features & (1U<<31)) || vm_command(10, 0).x != 0x564d5868) return 0;
    vm_command(41, 0x45414552); // Read VMMouse protocol ID.
    if (vm_command(40, 0).value != 1 || vm_command(39, 1).value != 0x3442554a) {
        vm_command(41, 0xf5);
        return 0;
    }
    vm_command(41, 0x53424152);
    return 1;
}
#endif

int mouse_poll(void) {
#ifdef __x86_64__
    if (!absolute_mode) return 0;
    uint32_t available = vm_command(40, 0).value;
    if (available > 1024 || (available & 3)) {
        vm_command(41, 0xf5);
        absolute_mode = 0;
        mouse_cycle = 0;
        left_button = right_button = 0;
        serial_write_line("[input] invalid VMMouse queue, using PS/2");
        return 0;
    }
    while (available >= 4) {
        vm_reply_t event = vm_command(39, 4);
        available -= 4;
        if (event.x > 65535 || event.y > 65535) continue;
        int buttons = ((event.value & 0x20) ? 1 : 0) | ((event.value & 0x10) ? 2 : 0);
        int changed = buttons != (left_button | right_button);
        mouse_absolute((event.x * vbe_get_width()) >> 16,
                       (event.y * vbe_get_height()) >> 16, buttons);
        if (event.wheel) return (int32_t)event.wheel < 0 ? -1 : 1;
        // Preserve a short press and release even when both arrived during repaint.
        if (changed) break;
    }
#endif
    return 0;
}

void mouse_wait(uint8_t type) {
    uint32_t timeout = 100000;
    if (type == 0) {
        while (timeout--) {
            if ((inb(0x64) & 1) == 1) return;
        }
    } else {
        while (timeout--) {
            if ((inb(0x64) & 2) == 0) return;
        }
    }
}

void mouse_write(uint8_t write) {
    mouse_wait(1);
    outb(0x64, 0xD4);
    mouse_wait(1);
    outb(0x60, write);
}

uint8_t mouse_read() {
    mouse_wait(0);
    return inb(0x60);
}

void init_mouse() {
    mouse_wait(1);
    outb(0x64, 0xA8); 
    mouse_write(0xFF);
    mouse_read();     
    mouse_read();     
    mouse_read();     
    mouse_write(0xF6);
    mouse_read();
    mouse_write(0xF3);
    mouse_read();
    mouse_write(200);
    mouse_read();
    mouse_write(0xF4);
    mouse_read();
    mouse_wait(1);
    outb(0x64, 0x20);
    mouse_wait(0);
    uint8_t status = (inb(0x60) | 0x43) & ~0x30;
    mouse_wait(1);
    outb(0x64, 0x60);
    mouse_wait(1);
    outb(0x60, status);
    mouse_wait(1);
    outb(0x64, 0xAE);
#ifdef __x86_64__
    if (LIVE_BOOT) absolute_mode = vm_pointer_init();
#endif
    serial_write_line(absolute_mode ? "[input] VMMouse absolute" : "[input] PS/2 relative");
}

void handle_mouse() {
    while (1) {
        uint8_t status = inb(0x64);
        if (!(status & 0x01)) break;
        
        if (!(status & 0x20)) break; 

        uint8_t data = inb(0x60);
        if (absolute_mode) continue;

        if (mouse_cycle == 0 && !(data & 0x08)) continue;

        mouse_packet[mouse_cycle++] = data;

        if (mouse_cycle == 3) {
            mouse_cycle = 0;
            
            if (!(mouse_packet[0] & 0x08)) continue;
            if (mouse_packet[0] & 0xC0) continue; // Discard overflow

            left_button = (mouse_packet[0] & 0x01);
            right_button = (mouse_packet[0] & 0x02);

            int x_rel = (int)mouse_packet[1];
            int y_rel = (int)mouse_packet[2];
            
            if (mouse_packet[0] & 0x10) x_rel -= 256;
            if (mouse_packet[0] & 0x20) y_rel -= 256;
            
            
            x_rel *= 2;
            y_rel *= 2;
            if (x_rel > 6) x_rel += x_rel / 2;
            if (x_rel < -6) x_rel += x_rel / 2;
            if (y_rel > 6) y_rel += y_rel / 2;
            if (y_rel < -6) y_rel += y_rel / 2;

            int new_x = mouse_x + x_rel;
            int new_y = mouse_y - y_rel;
            
            int max_w = (int)vbe_get_width();
            int max_h = (int)vbe_get_height();
            
            if (new_x < 0) new_x = 0;
            if (new_y < 0) new_y = 0;
            if (new_x >= max_w) new_x = max_w - 1;
            if (new_y >= max_h) new_y = max_h - 1;
            
            if (new_x != mouse_x || new_y != mouse_y) {
                mouse_x = new_x;
                mouse_y = new_y;
                mouse_moved = 1;
            }
        }
    }
    outb(0xA0, 0x20);
    outb(0x20, 0x20);
}
int get_mouse_x() { return mouse_x; }
int get_mouse_y() { return mouse_y; }
int mouse_left_pressed() { return left_button; }
int mouse_right_pressed() { return right_button; }
int mouse_consume_moved() {
    int moved = mouse_moved;
    mouse_moved = 0;
    return moved;
}
