#include "sd_card.h"
#include <SPI.h>
#include <SD.h>
#include "pins.h"
#include "app_config.h"
#include "spi_bus.h"
#include "safe_serial.h"   // Serial that never waits (see the header)

static bool ready = false;

bool sdBegin() {
    if (PIN_SD_CS < 0) {
        Serial.println("SD: disabled (PIN_SD_CS is -1 in include/pins.h)");
        return false;
    }
    SpiBusGuard guard;
    // Same pins and same SPI2 peripheral as the display; the display driver
    // runs with bus_shared so each side sets the bus up again before use.
    SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI, -1);
    ready = SD.begin(PIN_SD_CS, SPI, SD_SPI_HZ);
    Serial.printf("SD: %s\n", ready ? "mounted" : "not found");
    return ready;
}

bool sdReady() { return ready; }

bool sdExists(const char *path) {
    if (!ready) return false;
    SpiBusGuard guard;
    return SD.exists(path);
}

uint8_t *sdReadFile(const char *path, size_t &size) {
    size = 0;
    if (!ready) return nullptr;
    SpiBusGuard guard;
    File f = SD.open(path, FILE_READ);
    if (!f) return nullptr;
    size = f.size();
    uint8_t *buf = (uint8_t *)heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (buf && f.read(buf, size) != size) {
        heap_caps_free(buf);
        buf = nullptr;
    }
    f.close();
    if (!buf) size = 0;
    return buf;
}
