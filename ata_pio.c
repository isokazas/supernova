#include "ata_pio.h"
#include "ports.h"

#define ATA_DATA       0x1F0
#define ATA_SECTOR_COUNT 0x1F2
#define ATA_LBA_LOW    0x1F3
#define ATA_LBA_MID    0x1F4
#define ATA_LBA_HIGH   0x1F5
#define ATA_DRIVE      0x1F6
#define ATA_STATUS     0x1F7
#define ATA_COMMAND    0x1F7
#define ATA_ALT_STATUS 0x3F6

#define ATA_STATUS_ERR  0x01
#define ATA_STATUS_DRQ  0x08
#define ATA_STATUS_DF   0x20
#define ATA_STATUS_DRDY 0x40
#define ATA_STATUS_BSY  0x80
#define ATA_LBA28_LIMIT 0x10000000u
#define ATA_TIMEOUT     1000000u

static void io_delay(void) {
    for (int i = 0; i < 4; ++i) (void)port_byte_in(ATA_ALT_STATUS);
}

static int wait_status(uint8_t mask, uint8_t expected) {
    for (uint32_t i = 0; i < ATA_TIMEOUT; ++i) {
        uint8_t status = port_byte_in(ATA_STATUS);
        if (status == 0xFF) return 0;
        if (!status || (status & ATA_STATUS_BSY)) continue;
        if (status & (ATA_STATUS_ERR | ATA_STATUS_DF)) return 0;
        if ((status & mask) == expected) return 1;
    }
    return 0;
}

static int select_sector(uint32_t lba) {
    if (lba >= ATA_LBA28_LIMIT) return 0;
    port_byte_out(ATA_DRIVE, (uint8_t)(0xE0 | ((lba >> 24) & 0x0F)));
    io_delay();
    if (!wait_status(ATA_STATUS_DRDY, ATA_STATUS_DRDY)) return 0;

    port_byte_out(ATA_SECTOR_COUNT, 1);
    port_byte_out(ATA_LBA_LOW, (uint8_t)lba);
    port_byte_out(ATA_LBA_MID, (uint8_t)(lba >> 8));
    port_byte_out(ATA_LBA_HIGH, (uint8_t)(lba >> 16));
    return 1;
}

int ata_read_sector(uint32_t lba, uint8_t *buffer) {
    if (!buffer || !select_sector(lba)) return 0;
    port_byte_out(ATA_COMMAND, 0x20);
    if (!wait_status(ATA_STATUS_DRQ, ATA_STATUS_DRQ)) return 0;

    for (uint32_t i = 0; i < 256; ++i) {
        uint16_t word = port_word_in(ATA_DATA);
        buffer[i * 2] = (uint8_t)word;
        buffer[i * 2 + 1] = (uint8_t)(word >> 8);
    }
    return 1;
}

int ata_write_sector(uint32_t lba, const uint8_t *buffer) {
    if (!buffer || !select_sector(lba)) return 0;
    port_byte_out(ATA_COMMAND, 0x30);
    if (!wait_status(ATA_STATUS_DRQ, ATA_STATUS_DRQ)) return 0;

    for (uint32_t i = 0; i < 256; ++i) {
        uint16_t word = (uint16_t)buffer[i * 2] |
                        (uint16_t)((uint16_t)buffer[i * 2 + 1] << 8);
        port_word_out(ATA_DATA, word);
    }

    if (!wait_status(ATA_STATUS_DRDY, ATA_STATUS_DRDY)) return 0;
    port_byte_out(ATA_COMMAND, 0xE7);
    return wait_status(ATA_STATUS_DRDY, ATA_STATUS_DRDY);
}
