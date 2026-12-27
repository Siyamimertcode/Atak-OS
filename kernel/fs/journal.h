#ifndef ATAK_JOURNAL_H
#define ATAK_JOURNAL_H
#include <stdint.h>
#define ATAK_DIR_LBA 2048U
#define ATAK_DIR_COUNT 8U
#define ATAK_LOG_LBA (ATAK_DIR_LBA + ATAK_DIR_COUNT)
#define ATAK_LOG_END (ATAK_LOG_LBA + 1U + ATAK_DIR_COUNT)

int journal_read(uint8_t *directory);
int journal_commit(const uint8_t *directory);
int journal_replay(const uint8_t *directory);
#endif
