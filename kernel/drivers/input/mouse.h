#ifndef MOUSE_H
#define MOUSE_H
#include <stdint.h>
void mouse_absolute(int x, int y, int buttons);
void init_mouse();
int mouse_poll(void);
void handle_mouse();
int get_mouse_x();
int get_mouse_y();
int mouse_left_pressed();
int mouse_right_pressed();
int mouse_consume_moved();
#endif
