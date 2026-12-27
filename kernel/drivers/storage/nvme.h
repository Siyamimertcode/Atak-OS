#ifndef ATAK_NVME_H
#define ATAK_NVME_H
#include <stdint.h>

int nvme_mount_atakfs(void);
int nvme_read(uint32_t lba, uint8_t *data);
int nvme_write(uint32_t lba, const uint8_t *data);
#endif
