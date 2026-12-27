#include "journal.h"
#include "storage.h"
#include "string.h"

static uint32_t checksum(const uint8_t *bytes) {
    uint32_t crc = ~0U;
    for (unsigned i = 0; i < ATAK_DIR_COUNT * 512; i++) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320U : 0U);
    }
    return ~crc;
}

static int read_directory(uint32_t base, uint8_t *directory) {
    for (unsigned i = 0; i < ATAK_DIR_COUNT; i++)
        if (storage_read_sector(base + i, directory + i * 512)) return -1;
    return 0;
}

static int write_directory(uint32_t base, const uint8_t *directory) {
    for (unsigned i = 0; i < ATAK_DIR_COUNT; i++)
        if (storage_write_sector(base + i, directory + i * 512)) return -1;
    return 0;
}

// A committed copy remains authoritative until every home sector is durable.
static int checkpoint(const uint8_t *directory) {
    static const uint8_t clear[512] = {0};
    if (write_directory(ATAK_DIR_LBA, directory)) return -1;
    return storage_write_sector(ATAK_LOG_LBA, clear);
}

int journal_read(uint8_t *directory) {
    uint8_t header[512];
    uint32_t crc;
    int pending = 0;
    if (storage_read_sector(ATAK_LOG_LBA, header)) return -1;
    for (unsigned i = 0; i < sizeof(header); i++) pending |= header[i];
    if (!pending) return read_directory(ATAK_DIR_LBA, directory);
    if (memcmp(header, "ATAKLOG1", 8)) return -1;
    memcpy(&crc, header + 8, sizeof(crc));
    for (unsigned i = 12; i < sizeof(header); i++) if (header[i]) return -1;
    if (read_directory(ATAK_LOG_LBA + 1, directory) || checksum(directory) != crc) return -1;
    return 1;
}

int journal_commit(const uint8_t *directory) {
    uint8_t header[512] = "ATAKLOG1";
    uint32_t crc = checksum(directory);
    memcpy(header + 8, &crc, sizeof(crc));
    if (write_directory(ATAK_LOG_LBA + 1, directory)) return -1;
    if (storage_write_sector(ATAK_LOG_LBA, header)) return -1;
    return checkpoint(directory);
}

int journal_replay(const uint8_t *directory) {
    return checkpoint(directory);
}
