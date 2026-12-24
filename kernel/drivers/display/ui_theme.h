#ifndef UI_THEME_H
#define UI_THEME_H

#ifdef ATAK_SHELL
extern int ui_light;
#define TONE(dark,light) (ui_light ? (light) : (dark))
#else
#define TONE(dark,light) (dark)
#endif

#define UI_RADIUS_SM 6
#define UI_RADIUS_MD 10
#define UI_RADIUS_LG 14

#define UI_DESKTOP_TOP        0x061122
#define UI_DESKTOP_BOTTOM     0x102D50
#define UI_DESKTOP_GLOW       0x125884

#define UI_SURFACE_0          TONE(0x071426,0xF8FBFF)
#define UI_SURFACE_1          TONE(0x10243B,0xE7F0FA)
#define UI_SURFACE_2          TONE(0x193450,0xD4E5F5)
#define UI_SURFACE_3          TONE(0x234360,0xBFD9EF)

#define UI_BORDER_SOFT        TONE(0x24415E,0xBDD1E4)
#define UI_BORDER_STRONG      TONE(0x3C607F,0x7797BB)

#define UI_ACCENT             0x56C5F7
#define UI_ACCENT_ALT         TONE(0x82DDFF,0x005A91)
#define UI_ACCENT_DEEP        TONE(0x135579,0xABD7F6)
#define UI_SUCCESS            TONE(0x51E2B4,0x006449)
#define UI_WARNING            TONE(0xF4D35E,0x874900)
#define UI_DANGER             TONE(0xFF6B6B,0xB92538)

#define UI_TEXT               TONE(0xF1F7FF,0x112840)
#define UI_TEXT_MUTED         TONE(0xB4C9DF,0x324D66)
#define UI_TEXT_SUBTLE        TONE(0x99B6CE,0x47617C)
#define UI_TEXT_DARK          0x1A2430

#define UI_FOLDER             0xFFCB69
#define UI_FILE               0xE7EDF4

#define UI_TASKBAR_BG         0x061021
#define UI_TASKBAR_MID        0x0D2037
#define UI_TASKBAR_EDGE       0x315776

#endif
