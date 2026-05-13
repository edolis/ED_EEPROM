#ifndef ED_EEPROM_H
#define ED_EEPROM_H

#include "ed_i2c.h"
#include "driver/i2c_master.h"

/* ------------------------------------------------------------------ */
/*  Chip model selection                                               */
/* ------------------------------------------------------------------ */
enum class EEPModel {
    AT24C16,    //   2 KB, single‑byte addr, 16‑byte page
    AT24C32,    //   4 KB, two‑byte addr, 32‑byte page
    AT24C64,    //   8 KB, two‑byte addr, 32‑byte page
    AT24C128,   //  16 KB, two‑byte addr, 64‑byte page
    AT24C256,   //  32 KB, two‑byte addr, 64‑byte page
    AT24C512    //  64 KB, two‑byte addr, 128‑byte page
};

class EEPROM {
public:
    /**
     * @param bus        Initialised I²C bus object (from ED_SYS)
     * @param model      Exact chip model – determines capacity, page size, addressing
     * @param i2c_addr   7‑bit I²C address. For AT24C32‑512 this is set by the A0‑A2
     *                   pins (default 0x50). For AT24C16 this parameter is ignored
     *                   and the address is forced to 0x50.
     */
    EEPROM(const I2CBus& bus, EEPModel model, uint8_t i2c_addr = 0x50);
    ~EEPROM();

    EEPROM(const EEPROM&) = delete;
    EEPROM& operator=(const EEPROM&) = delete;

    /** Read a block of bytes from the EEPROM */
    esp_err_t read(uint16_t mem_addr, uint8_t *data, size_t len) const;

    /** Write a block of bytes, automatically handling page boundaries */
    esp_err_t write(uint16_t mem_addr, const uint8_t *data, size_t len) const;

    /** Total capacity in bytes */
    size_t capacity() const { return m_capacity; }

private:
    // We hold up to 8 device handles (AT24C16 uses 8, others use 1)
    i2c_master_dev_handle_t m_dev_handles[8] = { nullptr };
    uint8_t m_num_handles = 1;        // 1 for normal chips, 8 for AT24C16

    EEPModel m_model;
    size_t m_capacity;               // bytes
    size_t m_pageSize;               // bytes
    bool   m_singleByteAddr;         // true only for AT24C16

    // Return the correct device handle for a given memory address
    i2c_master_dev_handle_t dev_handle_for_addr(uint16_t addr) const;

    // Low‑level page write (already handles address + data correctly)
    esp_err_t write_page(uint16_t addr, const uint8_t *data, size_t len) const;
};

#endif