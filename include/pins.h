// Pin map for the StreamdeckV2 PCB, traced from the KiCad netlist (U1 pads)
// to the ESP32-S3-DevKitC-1 v1.1 pinout.
#pragma once
#include <stdint.h>

// Shared SPI bus: display, touch and SD card
#define PIN_SPI_SCK   12
#define PIN_SPI_MOSI  11
#define PIN_SPI_MISO  13
#define PIN_LCD_DC     9
#define PIN_LCD_CS    10
#define PIN_TOUCH_CS  14   // XPT2046 chip select (T_IRQ is not wired to the ESP32, so touch is polled)

// SD card chip select goes through JP1: bridge its middle pad to GPIO38 or GPIO48,
// then set the same number here. -1 = no SD card (icons fall back, nothing breaks).
#ifndef PIN_SD_CS
#define PIN_SD_CS -1
#endif

// Key matrix and encoders (used from step 4 on)
static const uint8_t ROW_PINS[4] = {2, 42, 41, 40};
static const uint8_t COL_PINS[5] = {39, 47, 21, 3, 8};
static const uint8_t ENC_A[4] = {4, 6, 15, 17};
static const uint8_t ENC_B[4] = {5, 7, 16, 18};

// Battery voltage through the 100k/100k divider
#define PIN_VBAT_ADC   1
