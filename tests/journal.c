#include <assert.h>
#include <stdio.h>
#include "journal.h"
#include "storage.h"
#include "string.h"

static uint8_t sectors[ATAK_LOG_END - ATAK_DIR_LBA][512];
static int writes, stop_at;

int storage_write_sector(uint32_t lba, const uint8_t* data) {
    assert(lba >= ATAK_DIR_LBA && lba < ATAK_LOG_END);
    if (writes++ == stop_at) return -1;
    memcpy(sectors[lba - ATAK_DIR_LBA], data, 512);
    return 0;
}

int storage_read_sector(uint32_t lba, uint8_t* data) {
    assert(lba >= ATAK_DIR_LBA && lba < ATAK_LOG_END);
    memcpy(data, sectors[lba - ATAK_DIR_LBA], 512);
    return 0;
}

int main(void) {
    uint8_t old[4096], next[4096], result[4096];
    memset(old, 0x31, sizeof(old));
    memset(next, 0x92, sizeof(next));
    for (int cut=0; cut<=18; cut++) {
        memset(sectors, 0, sizeof(sectors));
        memcpy(sectors, old, sizeof(old));
        writes=0;
        stop_at=cut;
        assert(journal_commit(next)==(cut<18 ? -1 : 0));
        int pending=journal_read(result);
        assert(pending==(cut>=9 && cut<18));
        assert(!memcmp(result, cut<9 ? old : next, sizeof(result)));
        if (pending) {
            stop_at=-1;
            assert(!journal_replay(result));
            assert(!journal_read(result));
            assert(!memcmp(result,next,sizeof(next)));
        }
    }
    writes=0;
    stop_at=9;
    assert(journal_commit(old)==-1);
    sectors[9][3]^=1;
    assert(journal_read(result)==-1);
    assert(!memcmp(sectors,next,sizeof(next)));
    puts("19 commit boundaries and corrupt journal OK");
    return 0;
}
