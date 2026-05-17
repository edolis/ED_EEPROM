#include "ed_eeprom.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <cstring>

static const char *TAG = "ed_eeprom";
static constexpr TickType_t kWriteCycleMs = pdMS_TO_TICKS(5);
static constexpr TickType_t kTimeoutMs    = pdMS_TO_TICKS(10);

// Chip parameters: capacity, page size, single‑byte address flag
struct ChipInfo {
    size_t capacity;
    size_t page_size;
    bool   single_byte_addr;
};

static const ChipInfo kChipDB[] = {
    { 2048,   16, true  },  // AT24C16
    { 4096,   32, false },  // AT24C32
    { 8192,   32, false },  // AT24C64
    { 16384,  64, false },  // AT24C128
    { 32768,  64, false },  // AT24C256
    { 65536, 128, false }   // AT24C512
};

EEPROM::EEPROM(I2CBus &bus, EEPModel model, uint8_t i2c_addr)
    : m_bus(bus)
    , m_model(model)
    , m_base_addr(i2c_addr)
{
    const auto &info = kChipDB[static_cast<int>(model)];
    m_capacity       = info.capacity;
    m_page_size      = info.page_size;
    m_single_byte_addr = info.single_byte_addr;

    ESP_LOGI(TAG, "EEPROM model %d ready, capacity=%u, page_size=%u, single_byte=%d",
             static_cast<int>(model), m_capacity, m_page_size, m_single_byte_addr);
}

uint8_t EEPROM::get_i2c_addr(uint16_t mem_addr) const {
    if (m_single_byte_addr) {
        // AT24C16: address = base | (upper 3 bits of memory address)
        return m_base_addr | ((mem_addr >> 8) & 0x07);
    } else {
        return m_base_addr;
    }
}

esp_err_t EEPROM::read(uint16_t mem_addr, uint8_t *data, size_t len) const {
    if (!data || len == 0) return ESP_ERR_INVALID_ARG;
    if (mem_addr + len > m_capacity) return ESP_ERR_INVALID_ARG;

    uint8_t addr_bytes[2];
    size_t addr_len;

    if (m_single_byte_addr) {
        addr_bytes[0] = mem_addr & 0xFF;
        addr_len = 1;
    } else {
        addr_bytes[0] = (mem_addr >> 8) & 0xFF;
        addr_bytes[1] = mem_addr & 0xFF;
        addr_len = 2;
    }

    uint8_t dev_addr = get_i2c_addr(mem_addr);
    return m_bus.write_then_read(dev_addr, addr_bytes, addr_len, data, len);
}

esp_err_t EEPROM::write(uint16_t mem_addr, const uint8_t *data, size_t len) const {
    if (!data || len == 0) return ESP_ERR_INVALID_ARG;
    if (mem_addr + len > m_capacity) return ESP_ERR_INVALID_ARG;

    size_t remaining = len;
    uint16_t addr = mem_addr;
    const uint8_t *src = data;

    while (remaining > 0) {
        // Bytes until next page boundary
        size_t chunk = m_page_size - (addr % m_page_size);
        if (chunk > remaining) chunk = remaining;

        esp_err_t err = write_page(addr, src, chunk);
        if (err != ESP_OK) return err;

        vTaskDelay(kWriteCycleMs);   // wait for internal write cycle
        src += chunk;
        addr += chunk;
        remaining -= chunk;
    }
    return ESP_OK;
}

esp_err_t EEPROM::write_page(uint16_t addr, const uint8_t *data, size_t len) const {
    // Build the command buffer: address bytes + data
    uint8_t buf[2 + 128];  // max page size is 128 for AT24C512
    size_t offset = 0;

    if (m_single_byte_addr) {
        buf[offset++] = addr & 0xFF;
    } else {
        buf[offset++] = (addr >> 8) & 0xFF;
        buf[offset++] = addr & 0xFF;
    }

    memcpy(&buf[offset], data, len);
    uint8_t dev_addr = get_i2c_addr(addr);
    return m_bus.write(dev_addr, buf, offset + len);
}