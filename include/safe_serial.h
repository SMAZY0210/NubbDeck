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
};

extern SafeSerialClass SafeSerial;

#ifndef SAFE_SERIAL_IMPL
#define Serial SafeSerial
#endif
