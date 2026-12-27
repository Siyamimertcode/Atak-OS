#include "nvme.h"
#include "journal.h"
#include "pci.h"
#include "paging.h"
#include "string.h"
#include "serial.h"

// One command in flight per queue. DMA pages remain reserved after a timeout.
#define DEPTH 16
#define SECTORS 32768U
#define POLL_LIMIT 1000000U
typedef struct {
    uint32_t op, ns;
    uint64_t reserved, metadata, prp1, prp2;
    uint32_t cdw[6];
} command_t;
_Static_assert(sizeof(command_t) == 64, "NVMe command size");

typedef struct {
    command_t *sq;
    volatile uint32_t *cq;
    unsigned tail, head, phase, id;
} queue_t;

static queue_t admin, io;
static volatile uint32_t *regs;
static uint8_t *dma;
static int failed, mounted;

static int ready(unsigned state) {
    for (unsigned i=0; i<POLL_LIMIT; i++) {
        unsigned status=regs[0x1c/4];
        if (status & 2) return -1;
        if ((status & 1)==state) return 0;
        __asm__ volatile("pause");
    }
    return -1;
}

static int submit(queue_t *q, command_t cmd) {
    if (failed) return -1;
    unsigned cid=q->tail;
    cmd.op |= cid<<16;
    q->sq[cid]=cmd;
    q->tail=(cid+1)%DEPTH;
    __asm__ volatile("sfence" ::: "memory");
    regs[1024+2*q->id]=q->tail;
    for (unsigned n=0; n<POLL_LIMIT; n++) {
        uint32_t result=q->cq[4*q->head+3];
        if (((result>>16)&1)!=q->phase) {
            __asm__ volatile("pause");
            continue;
        }
        __asm__ volatile("lfence" ::: "memory");
        if ((result&65535)!=cid || (result>>17)) break;
        if (++q->head==DEPTH) { q->head=0; q->phase^=1; }
        regs[1025+2*q->id]=q->head;
        return 0;
    }
    failed=1;
    serial_write_line("[nvme] completion failed, stopping I/O");
    return -1;
}

static int transfer(unsigned op, uint32_t lba) {
    if (lba>=SECTORS) return -1;
    return submit(&io,(command_t){.op=op,.ns=1,.prp1=(uintptr_t)dma,.cdw={lba}});
}

int nvme_read(uint32_t lba, uint8_t *data) {
    if (!mounted || !data || transfer(2,lba)) return -1;
    memcpy(data,dma,512);
    return 0;
}

int nvme_write(uint32_t lba, const uint8_t *data) {
    if (!mounted || failed || !data || lba<ATAK_DIR_LBA || (lba>=ATAK_LOG_END && lba<4096) || lba>=SECTORS)
        return -1;
    memcpy(dma,data,512);
    // Force unit access so successful writes survive a VM power cycle.
    return submit(&io,(command_t){.op=1,.ns=1,.prp1=(uintptr_t)dma,.cdw={lba,0,1U<<30}});
}

int nvme_mount_atakfs(void) {
    pci_device_info_t dev;
    pci_bar_info_t bar;
    // Restrict this first implementation to QEMU's emulated NVMe controller.
    if (pci_find_device(0x1b36,0x0010,&dev) || dev.class_code!=1 || dev.subclass!=8 ||
        pci_decode_bar(&dev,0,&bar) || !bar.present || bar.is_io || !bar.base) return -1;
    uint16_t control=pci_read16(dev.bus,dev.slot,dev.func,4);
    pci_write16(dev.bus,dev.slot,dev.func,4,control|6);
    regs=paging_map_physical(bar.base,0x2000,PAGING_FLAG_WRITE|PAGING_FLAG_CACHE_DISABLE);
    if (!regs || (regs[0]&65535)<DEPTH-1 || (regs[1]&0xf000f) || !(regs[1]&0x20)) return -1;
    regs[0x0c/4]=~0U;
    regs[0x14/4]=0;
    if (ready(0)) return -1;
    uint8_t *pages=alloc_physical_pages(5);
    if (!pages) return -1;
    memset(pages,0,5*4096);
    admin=(queue_t){.sq=(void*)pages,.cq=(void*)(pages+4096),.phase=1};
    io=(queue_t){.sq=(void*)(pages+8192),.cq=(void*)(pages+12288),.phase=1,.id=1};
    dma=pages+16384;
    regs[9]=(DEPTH-1)*0x10001;
    regs[10]=(uintptr_t)admin.sq;
    regs[11]=0;
    regs[12]=(uintptr_t)admin.cq;
    regs[13]=0;
    regs[5]=0x460001;
    if (ready(1)) return -1;
    if (submit(&admin,(command_t){.op=6,.ns=1,.prp1=(uintptr_t)dma})) return -1;
    unsigned fmt=dma[26]&15;
    if (*(uint64_t*)dma!=SECTORS || dma[26]!=fmt || dma[130+4*fmt]!=9 ||
        *(uint16_t*)(dma+128+4*fmt)!=0) return -1;
    uint32_t size=((DEPTH-1)<<16)|1;
    if (submit(&admin,(command_t){.op=5,.prp1=(uintptr_t)io.cq,.cdw={size,1}}) ||
        submit(&admin,(command_t){.op=1,.prp1=(uintptr_t)io.sq,.cdw={size,0x10001}})) return -1;
    if (transfer(2,0) || memcmp(dma,"ATAKFS01",8) || *(uint32_t*)(dma+8)!=SECTORS ||
        *(uint32_t*)(dma+12)!=2048 || *(uint32_t*)(dma+16)!=4096) return -1;
    mounted=1;
    serial_write_line("[nvme] AtakFS v1 mounted");
    return 0;
}
