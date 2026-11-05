// One lock for the SPI bus shared by the display and the SD card.
// Today both are only used from the UI task, but this keeps a future
// task (for example a sound player reading SD) from colliding with a screen flush.
#pragma once
#include <Arduino.h>

void spiBusInit();
void spiBusLock();
void spiBusUnlock();

struct SpiBusGuard {
    SpiBusGuard() { spiBusLock(); }
    ~SpiBusGuard() { spiBusUnlock(); }
};
