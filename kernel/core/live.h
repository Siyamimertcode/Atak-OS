#ifndef ATAK_LIVE_H
#define ATAK_LIVE_H

#define LIVE_SURFACE_SIZE (8UL * 1024 * 1024)
#define LIVE_DISK_BASE (LIVE_INFO->surfaces + 4 * LIVE_SURFACE_SIZE)
#define LIVE_DISK_SIZE (16UL * 1024 * 1024)
#define LIVE_SIGNATURE 0x4b415441U
#define LIVE_IMPORT ((void*)(LIVE_DISK_BASE + 512UL * 4000))
#define LIVE_IMPORT_LIMIT 16384U

typedef struct {
    unsigned int signature;
    unsigned int rgb;
    unsigned long long framebuffer;
    unsigned long surfaces;
    unsigned int persistent;
    unsigned int import_size;
} live_info_t;

#define LIVE_INFO ((live_info_t *)0x6000)
#ifdef __x86_64__
#define LIVE_BOOT (LIVE_INFO->signature == LIVE_SIGNATURE)
#else
#define LIVE_BOOT 0
#endif
#endif
