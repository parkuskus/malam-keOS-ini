#ifndef _DRIVER_DISK_H
#define _DRIVER_DISK_H
#include <stdint.h>
#include <stdbool.h>

#define ATA_IO_DATA         0x1F0
#define ATA_IO_ERROR        0x1F1
#define ATA_IO_FEATURES     0x1F1
#define ATA_IO_SECCOUNT     0x1F2
#define ATA_IO_LBA_LO       0x1F3
#define ATA_IO_LBA_MID      0x1F4
#define ATA_IO_LBA_HI       0x1F5
#define ATA_IO_DRIVE_HEAD   0x1F6
#define ATA_IO_STATUS       0x1F7
#define ATA_IO_COMMAND      0x1F7
#define ATA_CTRL_ALTSTATUS  0x3F6
#define ATA_CTRL_DEVCTRL    0x3F6

#define ATA_SR_BSY  0x80
#define ATA_SR_DRDY 0x40
#define ATA_SR_DF   0x20
#define ATA_SR_DRQ  0x08
#define ATA_SR_ERR  0x01

#define ATA_CMD_READ_SECTORS   0x20
#define ATA_CMD_WRITE_SECTORS  0x30
#define ATA_CMD_CACHE_FLUSH    0xE7

#define BLOCK_SIZE      512

struct BlockBuffer {
    uint8_t buf[BLOCK_SIZE];
} __attribute__((packed));

bool disk_read_blocks(void *buf, uint32_t lba, uint8_t count);
bool disk_write_blocks(const void *buf, uint32_t lba, uint8_t count);
#endif
