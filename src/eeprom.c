#include "eeprom.h"

void eeprom_read(uint32_t address, uint8_t *buf, uint16_t len) {
    uint16_t valid = 0;

    if (address < EEPROM_SIZE) {
        valid = (EEPROM_SIZE - address < len) ? (uint16_t)(EEPROM_SIZE - address) : len;
        spi_flash_read(address, buf, valid);
    }

    for (uint16_t i = valid; i < len; i++) {
        buf[i] = 0xff;
    }
}

bool eeprom_write(uint32_t address, const uint8_t *buf, uint16_t len) {
    if (address >= EEPROM_SIZE) {
        return true;
    }
    if (EEPROM_SIZE - address < len) {
        len = (uint16_t)(EEPROM_SIZE - address);
    }

    return spi_flash_write(address, buf, len);
}

bool eeprom_erase_sector(uint32_t sector) {
    if (sector >= EEPROM_SECTOR_COUNT) {
        return false;
    }

    return spi_flash_erase_sector(sector * EEPROM_SECTOR_SIZE);
}
