// MicroSD on the shared SPI bus (the display module's SD slot).
#pragma once
#include <Arduino.h>

bool sdBegin();                // call after displayBegin()
bool sdReady();
// Reads a whole file into PSRAM. Caller frees with heap_caps_free(). nullptr if missing.
uint8_t *sdReadFile(const char *path, size_t &size);
bool sdExists(const char *path);
