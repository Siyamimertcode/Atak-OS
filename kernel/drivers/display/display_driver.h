#ifndef ATAK_DISPLAY_DRIVER_H
#define ATAK_DISPLAY_DRIVER_H
#include <stdint.h>
void display_driver_init(uintptr_t base, int firmware, int rgb);
int display_driver_mode(int width, int height, int bpp, int old_width, int old_height);
#endif
