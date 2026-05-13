# ed_eeprom – Universal AT24C EEPROM Driver

A lightweight, **no‑dynamic‑allocation** C++ driver for the entire Microchip AT24Cxx I²C EEPROM family (16 Kbit → 512 Kbit).
Built on the modern ESP‑IDF I²C master driver (`driver/i2c_master.h`), it automatically adapts addressing, page size, and capacity to the selected chip.

## Features

* Supports **AT24C16, AT24C32, AT24C64, AT24C128, AT24C256, AT24C512**
* Automatic **page‑boundary handling** – any size `read()` / `write()` works
* Built‑in **write‑cycle timing** (5 ms delay after each page write)
* Selectable chip model via **`EEPModel` enum**
* No dynamic memory during read/write – only at construction
* Compatible with **ESP‑IDF v5.x** new I²C driver
* Integrates with `ED_SYS` I²C bus abstraction and `ed_board.h`

## Supported Chips

| Chip     | Capacity (bytes) | Page Size | I²C Addressing                |
|----------|------------------|-----------|-------------------------------|
| AT24C16  | 2 048 (2 KB)     | 16 bytes  | Single‑byte + embedded addr   |
| AT24C32  | 4 096 (4 KB)     | 32 bytes  | Two‑byte memory address       |
| AT24C64  | 8 192 (8 KB)     | 32 bytes  | Two‑byte memory address       |
| AT24C128 | 16 384 (16 KB)   | 64 bytes  | Two‑byte memory address       |
| AT24C256 | 32 768 (32 KB)   | 64 bytes  | Two‑byte memory address       |
| AT24C512 | 65 536 (64 KB)   | 128 bytes | Two‑byte memory address       |

## I²C Addressing Mode

The driver **automatically** selects the correct addressing scheme based on the chip model.

### AT24C32 … AT24C512 (two‑byte address)
The I²C device address is fixed (default `0x50`).
The memory address is sent as two bytes after the device address byte.

### AT24C16 (single‑byte address)
The chip ignores the **A0‑A2** pins and internally decodes the upper three bits of the memory address from the **I²C device address** itself.
To support this cleanly, the driver pre‑creates **8 device handles** (addresses `0x50`‑`0x57`) and selects the correct one for each transaction.

```mermaid
flowchart LR
    A[16-bit memory address] --> B{AT24C16?}
    B -->|Yes| C[Extract upper 3 bits]
    C --> D[Select device handle:<br/>0x50 + (addr>>8)&0x07]
    D --> E[Send 1-byte lower address]
    B -->|No| F[Use single device handle<br/>e.g. 0x50]
    F --> G[Send 2-byte memory address]
    E --> H[Data transfer]
    G --> H
```

## Usage

1. Include the necessary headers and select your board variant (from `ED_SYS`).
2. Create an `I2CBus` object.
3. Instantiate an `EEPROM` object with the correct model.
4. Call `read()` / `write()` anywhere inside the chip’s capacity.

```cpp
#define BOARD_VARIANT_ESP32C6_ZERO
#include "ed_board.h"
#include "ed_i2c.h"
#include "ed_eeprom.h"

extern "C" void app_main() {
    I2CBus i2c(I2C_NUM_0, ED_I2C_SDA, ED_I2C_SCL);

    // Example: AT24C16
    EEPROM eeprom(i2c, EEPModel::AT24C16);   // no address needed

    // Example: AT24C128 (address depends on A0-A2 pins)
    // EEPROM eeprom(i2c, EEPModel::AT24C128, 0x50);

    uint8_t data = 0xA5;
    eeprom.write(0x0010, &data, 1);           // write at offset 16

    uint8_t verify = 0;
    eeprom.read(0x0010, &verify, 1);          // read it back
    // verify == 0xA5
}
```

## API

### `enum class EEPModel`
- `AT24C16`, `AT24C32`, `AT24C64`, `AT24C128`, `AT24C256`, `AT24C512`

### `EEPROM(const I2CBus& bus, EEPModel model, uint8_t i2c_addr = 0x50)`
- `bus` – existing I²C bus object from `ED_SYS`
- `model` – exact chip model
- `i2c_addr` – 7‑bit I²C address (ignored for AT24C16)

### `esp_err_t read(uint16_t mem_addr, uint8_t *data, size_t len) const`
Reads `len` bytes starting at `mem_addr` into the buffer `data`.
Returns `ESP_OK` on success, or an error code if the address range exceeds chip capacity or the bus transaction fails.

### `esp_err_t write(uint16_t mem_addr, const uint8_t *data, size_t len) const`
Writes `len` bytes from `data` starting at `mem_addr`.
Automatically splits the write into page‑aligned chunks and waits the required write‑cycle time after each chunk.

### `size_t capacity() const`
Returns the total capacity in bytes.

## Hardware Considerations

* **Pull‑up resistors** – Use external 2.2 kΩ – 4.7 kΩ resistors on SDA and SCL. The internal pull‑ups (~45 kΩ) are too weak for reliable 400 kHz operation.
* **Write‑Protect (WP)** – Tie the WP pin to GND to enable writes. A floating WP may cause write failures.
* **I²C bus speed** – Default is 400 kHz. Works with most AT24Cxx chips. For noisy environments or long wires, reduce to 100 kHz by modifying `dev_cfg.scl_speed_hz` in the constructor.

## How It Works (Internal)

The constructor initialises one or more I²C device handles depending on the chip model.
For **AT24C16**, 8 handles are created (`0x50`–`0x57`). For all other models, a single handle is created with the user‑supplied address.
The private `dev_handle_for_addr()` picks the correct handle for any given memory address.

Write operations are broken into page‑aligned segments. After each segment, a 5 ms delay ensures the internal write cycle completes before the next transaction.

```mermaid
sequenceDiagram
    participant App
    participant EEPROM as EEPROM driver
    participant I2C as I2C Bus
    App->>EEPROM: write(addr, data, len)
    EEPROM->>EEPROM: split into pages
    loop for each page chunk
        EEPROM->>I2C: transmit address + chunk
        I2C-->>EEPROM: ACK
        EEPROM->>EEPROM: delay 5 ms
    end
    EEPROM-->>App: ESP_OK
```

## Integration with ED_SYS and ed_log_persist

This EEPROM driver is designed as a submodule (`ed_eeprom`) that depends on `ED_SYS` for the I²C bus.
The upcoming `ed_log_persist` library will use `EEPROM` objects to store offline log records and sensor data without caring about the underlying chip model.

## License

Provided as‑is under the project’s open‑source license.  