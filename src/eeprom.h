#ifndef __EEPROM_H
#define __EEPROM_H

#include "common.h"
#include "spi_flash.h"

/* Module memory, backed by the SPI flash. Reads past the end return 0xff. */
#define EEPROM_SIZE (SPI_FLASH_SIZE)
#define EEPROM_SECTOR_SIZE (SPI_FLASH_SECTOR_SIZE)
#define EEPROM_SECTOR_COUNT (EEPROM_SIZE / EEPROM_SECTOR_SIZE)

/* Read len bytes starting at address into buf */
void eeprom_read(uint32_t address, uint8_t *buf, uint16_t len);

/* Program len bytes at address, the area must be erased. Bytes past the end
 * are dropped. Returns false on a flash timeout. */
bool eeprom_write(uint32_t address, const uint8_t *buf, uint16_t len);

/* Erase sector number sector (EEPROM_SECTOR_SIZE bytes each). Returns false
 * if the sector does not exist or on a flash timeout. */
bool eeprom_erase_sector(uint32_t sector);

#endif /* __EEPROM_H */
