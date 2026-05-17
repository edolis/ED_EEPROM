#ifndef ED_EEPROM_H
#define ED_EEPROM_H

#include "ed_i2c.h"
#include <cstddef>

enum class EEPModel {
    AT24C16,   // 2 KB, single‑byte addr, 16‑byte page
    AT24C32,   // 4 KB, two‑byte addr, 32‑byte page
    AT24C64,   // 8 KB, two‑byte addr, 32‑byte page
    AT24C128,  // 16 KB, two‑byte addr, 64‑byte page
    AT24C256,  // 32 KB, two‑byte addr, 64‑byte page
    AT24C512   // 64 KB, two‑byte addr, 128‑byte page
};

class EEPROM {
public:
    /**
     * @param bus        I2C bus (must outlive this object)
     * @param model      Exact chip model
     * @param i2c_addr   Base I2C address (0x50 by default). For AT24C16 this is
     *                   the base address; the actual address used is
     *                   i2c_addr | ((mem_addr >> 8) & 0x07).
     */
    EEPROM(I2CBus &bus, EEPModel model, uint8_t i2c_addr = 0x50);
    ~EEPROM() = default;

    EEPROM(const EEPROM&) = delete;
    EEPROM& operator=(const EEPROM&) = delete;

    // Read a block of bytes
    esp_err_t read(uint16_t mem_addr, uint8_t *data, size_t len) const;

    // Write a block (handles page boundaries automatically)
    esp_err_t write(uint16_t mem_addr, const uint8_t *data, size_t len) const;

    size_t capacity() const { return m_capacity; }

private:
    I2CBus &m_bus;
    EEPModel m_model;
    uint8_t m_base_addr;        // I2C base address (0x50 for most)
    size_t m_capacity;
    size_t m_page_size;
    bool m_single_byte_addr;    // true for AT24C16

    // Compute the actual I2C address for a given memory address (handles AT24C16)
    uint8_t get_i2c_addr(uint16_t mem_addr) const;

    // Write a single page (no boundary crossing)
    esp_err_t write_page(uint16_t mem_addr, const uint8_t *data, size_t len) const;
};

#endif // ED_EEPROM_H