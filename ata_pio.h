#ifndef ATA_PIO_H
#define ATA_PIO_H

#include <stdint.h>

int ata_read_sector(uint32_t lba, uint8_t *buffer);
int ata_write_sector(uint32_t lba, const uint8_t *buffer);

#endif
