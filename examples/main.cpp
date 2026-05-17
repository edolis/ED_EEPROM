/**
* @file main.cpp
* @brief OTA test using ED_OTA library with MQTT commands, PFREQ, and firmware
 *
 * @author Emanuele Dolis (emanuele.dolis@gmail.com)
 * @version GIT_VERSION: v1.1.3-2-g1ca6c6c-dirty
 * @date 2026-05-14
 * @submodules-start
 *   ED_EEPROM : 618cbb7
 *   ED_MQTT   : v1.3.0-1-gf3cd70e
 *   ED_OTA    : v2.0.0-1-gce56994
 *   ED_S_JSON : v1.2.0-0-g89a8ae5
 *   ED_WIFI   : v1.0.0-1-g10b3d09
 * @submodules-end
 */
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <cstdio>
#include <cstring>


// ---------- Board & EEPROM ----------
#define BOARD_VARIANT_ESP32C6_ZERO // change to your actual board
#include "ed_board.h"
#include "ed_eeprom.h"
#include "ed_i2c.h"


static const char *TAG = "eeprom_test";

// Test size (smaller than chip capacity, but larger than one page)
static constexpr size_t kTestSize = 256;      // bytes
static constexpr uint16_t kTestAddr = 0x0000; // start address

extern "C" void app_main() {
  ESP_LOGI(TAG, "---- EEPROM test start ----");

  // 1. Create I²C bus (global, no dynamic allocation)
  I2CBus i2cBus(I2C_NUM_0, ED_I2C_SDA, ED_I2C_SCL);

  // 2. Create EEPROM object (I²C address 0x50)
  EEPROM eeprom(i2cBus, EEPModel::AT24C16); // AT24C16
  // 3. Generate test data
  uint8_t txData[kTestSize];
  uint8_t rxData[kTestSize] = {0};

  for (size_t i = 0; i < kTestSize; i++) {
    txData[i] = (uint8_t)(i & 0xFF);
  }

  // 4. Write test data
  esp_err_t err = eeprom.write(kTestAddr, txData, kTestSize);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Write failed: %s", esp_err_to_name(err));
    return;
  }
  ESP_LOGI(TAG, "Written %u bytes to address 0x%04X", kTestSize, kTestAddr);

  // 5. Read back
  err = eeprom.read(kTestAddr, rxData, kTestSize);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Read failed: %s", esp_err_to_name(err));
    return;
  }
  ESP_LOGI(TAG, "Read %u bytes back", kTestSize);

  // 6. Verify
  size_t mismatchCount = 0;
  for (size_t i = 0; i < kTestSize; i++) {
    if (txData[i] != rxData[i]) {
      ESP_LOGE(TAG, "Mismatch at byte %u: wrote 0x%02X, read 0x%02X", i,
               txData[i], rxData[i]);
      mismatchCount++;
      if (mismatchCount >= 10) {
        ESP_LOGE(TAG, "Too many errors, stopping compare.");
        break;
      }
    }
  }

  if (mismatchCount == 0) {
    ESP_LOGI(TAG, "TEST PASSED – all %u bytes match.", kTestSize);
  } else {
    ESP_LOGE(TAG, "TEST FAILED – %u mismatches.", mismatchCount);
  }

  // 7. Read a few bytes near the end for visual inspection
  uint8_t snippet[16];
  err = eeprom.read(kTestSize - 16, snippet, sizeof(snippet));
  if (err == ESP_OK) {
    char buf[64];
    for (int i = 0; i < 16; i++) {
      snprintf(buf + 3 * i, 4, "%02X ", snippet[i]);
    }
    ESP_LOGI(TAG, "Last 16 bytes: %s", buf);
  }

  ESP_LOGI(TAG, "---- EEPROM test end ----");
}