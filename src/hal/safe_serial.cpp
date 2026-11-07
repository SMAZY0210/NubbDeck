#define SAFE_SERIAL_IMPL
#include "safe_serial.h"
#include "tusb.h"
#include "crumbs.h"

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

void SafeSerialClass::healthTick(bool pcTalking) {
    // A working link empties the send buffer within a millisecond or two of a write. Stuck:
    // data waiting in it that doesn't move, second after second.
    static uint32_t room = 0;   // the most free space ever seen = the buffer's size
    bool connected = tud_cdc_n_connected(0);
    uint32_t avail = tud_cdc_n_write_available(0);
    if (avail > room) room = avail;
    crumbsUsb(connected, avail, tud_mounted(), stuckSecs);
    if (!pcTalking || !connected || avail >= room) {
        stuckSecs = 0;
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(20));   // a second look: on a working link it has emptied by now
    if (tud_cdc_n_write_available(0) > avail) {
        stuckSecs = 0;
        return;
    }
    if (++stuckSecs >= 5) {
        // Still stuck: drop off the bus and come back. The PC sees the deck (keyboard and serial
        // port) leave and return within a second; the companion app reconnects by itself.
        tud_disconnect();
        delay(300);
        tud_connect();
        stuckSecs = 0;
        recovered++;
    }
}

int SafeSerialClass::available() { return Serial.available(); }
int SafeSerialClass::read() { return Serial.read(); }
int SafeSerialClass::peek() { return Serial.peek(); }
