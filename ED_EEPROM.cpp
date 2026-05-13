#include "ed_eeprom.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <cstring>

static const char *TAG = "ed_eeprom";
static constexpr TickType_t kWriteCycleMs = pdMS_TO_TICKS(5);
static constexpr TickType_t kTimeoutMs    = pdMS_TO_TICKS(10);

// -----------------------------------------------------------------------------
//  Chip‑model lookup table
// -----------------------------------------------------------------------------
struct ChipInfo {
    size_t capacity;        // bytes
    size_t pageSize;        // bytes
    bool   singleByteAddr;  // true for AT24C16
};

static const ChipInfo kChipDB[] = {
    { 2048,   16, true  },  // AT24C16
    { 4096,   32, false },  // AT24C32
    { 8192,   32, false },  // AT24C64
    { 16384,  64, false },  // AT24C128
    { 32768,  64, false },  // AT24C256
    { 65536, 128, false }   // AT24C512
};

// -----------------------------------------------------------------------------
//  Constructor
// -----------------------------------------------------------------------------
EEPROM::EEPROM(const I2CBus& bus, EEPModel model, uint8_t i2c_addr)
    : m_model(model)
{
    const auto& info = kChipDB[static_cast<int>(model)];
    m_capacity       = info.capacity;
    m_pageSize       = info.pageSize;
    m_singleByteAddr = info.singleByteAddr;

    i2c_device_config_t dev_cfg;
    memset(&dev_cfg, 0, sizeof(dev_cfg));
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.scl_speed_hz    = 400000;

    if (m_singleByteAddr) {
        // AT24C16: create a device handle for all 8 possible I²C addresses
        m_num_handles = 8;
        for (uint8_t i = 0; i < 8; i++) {
            dev_cfg.device_address = 0x50 | i;
            esp_err_t err = i2c_master_bus_add_device(bus.handle(), &dev_cfg,
                                                      &m_dev_handles[i]);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "Failed to add AT24C16 handle 0x%02X: %s",
                         dev_cfg.device_address, esp_err_to_name(err));
            }
        }
    } else {
        // AT24C32…512: single device handle at the given I²C address
        m_num_handles = 1;
        dev_cfg.device_address = i2c_addr;
        esp_err_t err = i2c_master_bus_add_device(bus.handle(), &dev_cfg,
                                                  &m_dev_handles[0]);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to add device at 0x%02X: %s",
                     i2c_addr, esp_err_to_name(err));
        }
    }

    ESP_LOGI(TAG, "EEPROM model %d ready, capacity=%u, page=%u",
             static_cast<int>(model), m_capacity, m_pageSize);
}

EEPROM::~EEPROM() {
    for (uint8_t i = 0; i < m_num_handles; i++) {
        if (m_dev_handles[i]) {
            i2c_master_bus_rm_device(m_dev_handles[i]);
        }
    }
}

// -----------------------------------------------------------------------------
//  Device handle selector (handles the embedded address for AT24C16)
// -----------------------------------------------------------------------------
i2c_master_dev_handle_t EEPROM::dev_handle_for_addr(uint16_t addr) const {
    if (m_singleByteAddr) {
        // Upper 3 bits of memory address select which handle to use
        uint8_t index = (addr >> 8) & 0x07;
        return m_dev_handles[index];
    } else {
        return m_dev_handles[0];
    }
}

// -----------------------------------------------------------------------------
//  Public read
// -----------------------------------------------------------------------------
esp_err_t EEPROM::read(uint16_t mem_addr, uint8_t *data, size_t len) const {
    if (!m_dev_handles[0] || !data || len == 0) return ESP_ERR_INVALID_ARG;
    if (mem_addr + len > m_capacity) return ESP_ERR_INVALID_ARG;

    i2c_master_dev_handle_t dev = dev_handle_for_addr(mem_addr);
    if (!dev) return ESP_FAIL;

    if (m_singleByteAddr) {
        // AT24C16: 1‑byte memory address
        uint8_t cmd[1] = { (uint8_t)(mem_addr & 0xFF) };
        return i2c_master_transmit_receive(dev, cmd, sizeof(cmd),
                                           data, len, kTimeoutMs);
    } else {
        // AT24C32…512: 2‑byte memory address
        uint8_t cmd[2] = { (uint8_t)(mem_addr >> 8),
                           (uint8_t)(mem_addr & 0xFF) };
        return i2c_master_transmit_receive(dev, cmd, sizeof(cmd),
                                           data, len, kTimeoutMs);
    }
}

// -----------------------------------------------------------------------------
//  Public write (page‑aware)
// -----------------------------------------------------------------------------
esp_err_t EEPROM::write(uint16_t mem_addr, const uint8_t *data, size_t len) const {
    if (!m_dev_handles[0] || !data || len == 0) return ESP_ERR_INVALID_ARG;
    if (mem_addr + len > m_capacity) return ESP_ERR_INVALID_ARG;

    size_t remaining = len;
    uint16_t addr = mem_addr;
    const uint8_t *src = data;

    while (remaining > 0) {
        uint16_t page_boundary = m_pageSize - (addr % m_pageSize);
        size_t chunk = (remaining < page_boundary) ? remaining : page_boundary;

        esp_err_t ret = write_page(addr, src, chunk);
        if (ret != ESP_OK) return ret;

        vTaskDelay(kWriteCycleMs);
        src += chunk;
        addr += chunk;
        remaining -= chunk;
    }
    return ESP_OK;
}

// -----------------------------------------------------------------------------
//  Page‑write helper
// -----------------------------------------------------------------------------
esp_err_t EEPROM::write_page(uint16_t addr, const uint8_t *data, size_t len) const {
    i2c_master_dev_handle_t dev = dev_handle_for_addr(addr);
    if (!dev) return ESP_FAIL;

    if (m_singleByteAddr) {
        // AT24C16: 1‑byte address + data
        uint8_t buf[1 + 16];   // max page = 16 bytes
        buf[0] = addr & 0xFF;
        memcpy(&buf[1], data, len);
        return i2c_master_transmit(dev, buf, 1 + len, kTimeoutMs);
    } else {
        // Two‑byte address + data (page sizes 32, 64, 128)
        uint8_t buf[2 + 128];  // worst case 128‑byte page
        buf[0] = (addr >> 8) & 0xFF;
        buf[1] = addr & 0xFF;
        memcpy(&buf[2], data, len);
        return i2c_master_transmit(dev, buf, 2 + len, kTimeoutMs);
    }
}