// Serial output that never waits.
//
// The deck has a battery, so it keeps running when the USB cable is pulled or the PC stops
// reading. The framework's USB serial (USBCDC::write) then waits forever for room that never
// comes, and the whole UI freezes on the next log line. This wrapper only writes what fits in
// the USB buffer right now and drops the rest.
//
// Include it after <Arduino.h> in every file of ours that uses Serial.
#pragma once
#include <Arduino.h>

class SafeSerialClass : public Stream {
  public:
    void begin(unsigned long baud);
    size_t write(uint8_t c) override { return write(&c, 1); }
    size_t write(const uint8_t *buf, size_t n) override;
    using Print::write;
    int available() override;
    int read() override;
    int peek() override;
    void flush() override {}   // never wait for the PC

    // Once a second. If the PC app is talking to us but our sending has been stuck for a few
    // seconds (the USB send buffer full and never emptied, which can happen after the PC stopped
    // reading mid-send), clear the buffer, and if that doesn't free it, reconnect USB.
    void healthTick(bool pcTalking);
    int recoveries() const { return recovered; }

  private:
    int stuckSecs = 0, recovered = 0;
};

extern SafeSerialClass SafeSerial;

#ifndef SAFE_SERIAL_IMPL
#define Serial SafeSerial
#endif
