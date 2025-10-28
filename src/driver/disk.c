#include "header/driver/disk.h"
#include "header/cpu/portio.h"
#include <stdint.h>
#include <stdbool.h>

static inline void io_wait_small(void){ out(0x80, 0); }

static bool ata_wait_bsy_clear(void){
    for (uint32_t i=0;i<1000000;i++){
        if ((in(ATA_IO_STATUS) & ATA_SR_BSY)==0) return true;
    }
    return false;
}
static bool ata_wait_drq_set(void){
    for (uint32_t i=0;i<1000000;i++){
        uint8_t st = in(ATA_IO_STATUS);
        if (st & (ATA_SR_ERR|ATA_SR_DF)) return false;
        if (st & ATA_SR_DRQ) return true;
    }
    return false;
}
static inline void ata_select_drive_lba28(uint32_t lba){
    out(ATA_IO_DRIVE_HEAD, (uint8_t)(0xE0 | ((lba>>24)&0x0F)));
}
static inline void ata_clear_ctrl(void){
    out(ATA_CTRL_DEVCTRL, 0x00);
    io_wait_small();
}

bool disk_read_blocks(void *buf, uint32_t lba, uint8_t count){
    uint32_t sectors = (count==0) ? 256u : (uint32_t)count;

    if (!ata_wait_bsy_clear()) return false;
    ata_clear_ctrl();

    ata_select_drive_lba28(lba); io_wait_small();
    out(ATA_IO_SECCOUNT, count);               // 0 -> 256 sektor (di device)
    out(ATA_IO_LBA_LO,   (uint8_t)(lba & 0xFF));
    out(ATA_IO_LBA_MID,  (uint8_t)((lba>>8) & 0xFF));
    out(ATA_IO_LBA_HI,   (uint8_t)((lba>>16)& 0xFF));
    out(ATA_IO_COMMAND,  ATA_CMD_READ_SECTORS);

    uint16_t *p = (uint16_t*)buf;
    for (uint32_t s=0; s<sectors; s++){
        if (!ata_wait_drq_set()) return false;
        for (int i=0;i<256;i++) *p++ = in16(ATA_IO_DATA);
        io_wait_small();
    }
    return true;
}

bool disk_write_blocks(const void *buf, uint32_t lba, uint8_t count){
    uint32_t sectors = (count==0) ? 256u : (uint32_t)count;

    if (!ata_wait_bsy_clear()) return false;
    ata_clear_ctrl();

    ata_select_drive_lba28(lba); io_wait_small();
    out(ATA_IO_SECCOUNT, count);               // 0 -> 256 sektor
    out(ATA_IO_LBA_LO,   (uint8_t)(lba & 0xFF));
    out(ATA_IO_LBA_MID,  (uint8_t)((lba>>8) & 0xFF));
    out(ATA_IO_LBA_HI,   (uint8_t)((lba>>16)& 0xFF));
    out(ATA_IO_COMMAND,  ATA_CMD_WRITE_SECTORS);

    const uint16_t *p = (const uint16_t*)buf;
    for (uint32_t s=0; s<sectors; s++){
        if (!ata_wait_drq_set()) return false;
        for (int i=0;i<256;i++) out16(ATA_IO_DATA, *p++);
        io_wait_small();
    }
    out(ATA_IO_COMMAND, ATA_CMD_CACHE_FLUSH);
    if (!ata_wait_bsy_clear()) return false;
    return true;
}
