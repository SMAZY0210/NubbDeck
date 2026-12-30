#include "spi_bus.h"

static SemaphoreHandle_t mutex;

void spiBusInit() {
    if (!mutex) mutex = xSemaphoreCreateRecursiveMutex();
}

void spiBusLock() { xSemaphoreTakeRecursive(mutex, portMAX_DELAY); }
void spiBusUnlock() { xSemaphoreGiveRecursive(mutex); }
