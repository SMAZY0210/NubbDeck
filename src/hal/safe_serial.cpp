#define SAFE_SERIAL_IMPL
#include "safe_serial.h"

SafeSerialClass SafeSerial;

// The USB send buffer only holds 64 bytes, so a line goes out in pieces as the PC takes them.
// Wait at most this long for the PC to make room; after that it's treated as not reading
// (cable out, port stalled) and output is dropped without waiting until it reads again.
static const uint32_t STALL_MS = 30;
static bool stalled = false;

void SafeSerialClass::begin(unsigned long baud) {
    // Room for an album cover arriving while the screen is busy drawing (the PC paces it too)
    Serial.setRxBufferSize(8192);
    Serial.begin(baud);
    Serial.setTxTimeoutMs(0);   // don't wait for the write lock either
}

size_t SafeSerialClass::write(const uint8_t *buf, size_t n) {
    size_t done = 0;
    uint32_t lastProgress = millis();
    while (done < n) {
        int room = Serial.availableForWrite();
        if (room > 0) {
            stalled = false;
            size_t chunk = n - done < (size_t)room ? n - done : (size_t)room;
            // With this much room USBCDC::write sends it in one pass and returns
            Serial.write(buf + done, chunk);
            done += chunk;
            lastProgress = millis();
            continue;
        }
        if (stalled || millis() - lastProgress > STALL_MS) {
            stalled = true;   // the PC isn't reading: drop the rest
            break;
        }
        vTaskDelay(1);
    }
    return n;   // report it all as written, so callers never retry
}

int SafeSerialClass::available() { return Serial.available(); }
int SafeSerialClass::read() { return Serial.read(); }
int SafeSerialClass::peek() { return Serial.peek(); }
