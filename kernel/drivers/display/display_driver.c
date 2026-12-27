#include "display_driver.h"
#include "pci.h"
#include "serial.h"
#include "paging.h"
#include "io.h"

typedef struct {
    uint16_t (*read)(uint16_t);
    void (*write)(uint16_t, uint16_t);
} display_ops_t;

static volatile uint16_t *dispi;
static uint16_t mmio_read(uint16_t index) { return dispi[index]; }
static void mmio_write(uint16_t index,uint16_t value) { dispi[index]=value; }
static uint16_t port_read(uint16_t index) {
    outw(0x1ce,index);
    return inw(0x1cf);
}
static void port_write(uint16_t index,uint16_t value) {
    outw(0x1ce,index);
    outw(0x1cf,value);
}
static const display_ops_t ports={port_read,port_write};
static const display_ops_t mmio={mmio_read,mmio_write};
static const display_ops_t *driver;

void display_driver_init(uintptr_t base,int firmware,int rgb) {
    pci_device_info_t gpu;
    pci_bar_info_t fb,bar;
    driver=0;
    // Only program an adapter that owns the active firmware framebuffer.
    if (!rgb && !pci_find_device(0x1234,0x1111,&gpu) &&
        !pci_decode_bar(&gpu,0,&fb) && !fb.is_io && fb.base==base &&
        !pci_decode_bar(&gpu,2,&bar) && !bar.is_io && bar.base && bar.base<=UINTPTR_MAX) {
        dispi=paging_map_physical((uintptr_t)bar.base+0x500,32,
                                  PAGING_FLAG_WRITE|PAGING_FLAG_CACHE_DISABLE);
        if (dispi && (mmio_read(0)&0xfff0)==0xb0c0 && mmio_read(10)>=128)
            driver=&mmio;
    }
    if (!driver && !firmware && (port_read(0)&0xfff0)==0xb0c0) driver=&ports;
    serial_write_line(driver==&mmio ? "[display] Bochs PCI MMIO" :
                      driver==&ports ? "[display] DISPI I/O" :
                      firmware ? "[display] UEFI GOP framebuffer" : "[display] VBE framebuffer");
}

static void program(int width,int height,int bpp) {
    driver->write(4,0);
    driver->write(1,width);
    driver->write(2,height);
    driver->write(3,bpp);
    driver->write(4,0x41);
}

int display_driver_mode(int width,int height,int bpp,int old_width,int old_height) {
    if (!driver || (bpp!=24 && bpp!=32) || width<=0 || height<=0 ||
        width>1920 || height>1080) return 0;
    program(width,height,bpp);
    if (driver->read(1)==width && driver->read(2)==height &&
        driver->read(3)==bpp && driver->read(6)==width) return 1;
    program(old_width,old_height,bpp);
    return 0;
}
