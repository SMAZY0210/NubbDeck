#include "display.h"
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <Preferences.h>
#include <driver/gpio.h>
#include <soc/spi_reg.h>
#include <soc/gpio_sig_map.h>
#include "pins.h"
#include "app_config.h"
#include "spi_bus.h"
#include "safe_serial.h"   // Serial that never waits (see the header)

// MSP3520: ILI9488 + XPT2046 on one SPI bus (shared with the SD card).
class LGFX : public lgfx::LGFX_Device {
    lgfx::Panel_ILI9488 _panel;
    lgfx::Bus_SPI _bus;
    lgfx::Touch_XPT2046 _touch;

public:
    LGFX() {
        auto b = _bus.config();
        b.spi_host = SPI2_HOST;
        b.spi_mode = 0;
        b.freq_write = LCD_SPI_HZ;
        b.freq_read = 16000000;
        b.spi_3wire = false;
        b.use_lock = true;
        b.dma_channel = SPI_DMA_CH_AUTO;
        b.pin_sclk = PIN_SPI_SCK;
        b.pin_mosi = PIN_SPI_MOSI;
        b.pin_miso = PIN_SPI_MISO;
        b.pin_dc = PIN_LCD_DC;
        _bus.config(b);
        _panel.setBus(&_bus);

        auto p = _panel.config();
        p.pin_cs = PIN_LCD_CS;
        p.pin_rst = -1;          // tied to the DevKit's EN pin
        p.pin_busy = -1;
        p.panel_width = 320;
        p.panel_height = 480;
        p.readable = false;      // LCD MISO is not connected on the PCB
        p.invert = false;
        p.rgb_order = false;
        p.bus_shared = true;     // touch and SD share the bus
        _panel.config(p);

#if TOUCH_ENABLED
        auto t = _touch.config();
        t.spi_host = SPI2_HOST;
        t.freq = TOUCH_SPI_HZ;
        t.pin_sclk = PIN_SPI_SCK;
        t.pin_mosi = PIN_SPI_MOSI;
        t.pin_miso = PIN_SPI_MISO;
        t.pin_cs = PIN_TOUCH_CS;
        t.pin_int = -1;          // T_IRQ only goes to TP6, so touch is polled
        t.bus_shared = true;
        t.x_min = 0;
        t.x_max = 4095;
        t.y_min = 0;
        t.y_max = 4095;
        t.offset_rotation = 0;
        _touch.config(t);
        _panel.setTouch(&_touch);
#endif
        setPanel(&_panel);
    }
};

static LGFX lcd;
static bool touchOk = false;

static uint16_t *shot = nullptr;   // a copy of the screen, while displayShot() redraws it

static void flushCb(lv_display_t *disp, const lv_area_t *area, uint8_t *px) {
    int32_t w = lv_area_get_width(area), h = lv_area_get_height(area);
    if (shot) for (int32_t y = 0; y < h; y++) memcpy(shot + (area->y1 + y) * SCREEN_W + area->x1, px + y * w * 2, w * 2);
    {
        SpiBusGuard guard;
        lcd.startWrite();
        lcd.pushImage(area->x1, area->y1, w, h, (const lgfx::rgb565_t *)px);
        lcd.endWrite();
    }
    lv_display_flush_ready(disp);
}

static uint32_t tickCb() { return millis(); }

void displayShot() {
    shot = (uint16_t *)heap_caps_calloc(SCREEN_W * SCREEN_H, 2, MALLOC_CAP_SPIRAM);
    if (!shot) return;
    uint32_t t0 = millis();
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(nullptr);
    Serial.printf("\nshot %d %d %u\n", SCREEN_W, SCREEN_H, (unsigned)(millis() - t0));
    static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const uint8_t *p = (const uint8_t *)shot;
    char b[72];
    uint32_t lastFeed = millis();
    for (int i = 0; i < SCREEN_W * SCREEN_H * 2; i += 45) {   // 45 bytes: 60 characters
        int n = min(45, SCREEN_W * SCREEN_H * 2 - i), o = sprintf(b, "~%d ", i / 45);
        for (int k = 0; k < n; k += 3) {
            uint32_t v = p[i + k] << 16 | (k + 1 < n ? p[i + k + 1] << 8 : 0) | (k + 2 < n ? p[i + k + 2] : 0);
            for (int s = 18; s >= 0; s -= 6) b[o++] = B64[(v >> s) & 63];
        }
        b[o++] = 10;
        Serial.write((const uint8_t *)b, o);   // a line may get lost: they're numbered, and the PC asks again
        vTaskDelay(1);   // a steady stream at full speed can jam USB
        if (millis() - lastFeed > 500) {
            lastFeed = millis();
            feedLoopWDT();
        }
    }
    Serial.println("\nshotend");
    heap_caps_free(shot);
    shot = nullptr;
}

// Waits up to 10 s for a first touch so a dead panel never blocks start-up.
static bool waitForFirstTouch() {
    lcd.fillScreen(TFT_BLACK);
    lcd.setTextColor(TFT_WHITE);
    lcd.setTextDatum(textdatum_t::middle_center);
    lcd.setFont(&fonts::FreeSans12pt7b);
    lcd.drawString("Touch the screen to calibrate", SCREEN_W / 2, SCREEN_H / 2 - 14);
    lcd.setFont(&fonts::FreeSans9pt7b);
    lcd.setTextColor(TFT_DARKGREY);
    lcd.drawString("Skipping in 10 s", SCREEN_W / 2, SCREEN_H / 2 + 16);
    uint32_t t0 = millis();
    while (millis() - t0 < 10000) {
        TouchRaw r = touchReadRaw();
        if (r.pressed) {
            while (touchReadRaw().pressed) delay(20);   // wait for release
            return true;
        }
        delay(20);
    }
    return false;
}

#if TOUCH_CAL_INSET
// Waits for a steady press and returns its averaged raw position.
// False if nobody touches it for 20 s.
static bool readStableTouch(int32_t &rawX, int32_t &rawY) {
    const uint32_t t0 = millis();
    static constexpr int MAX_JITTER = 20;
    int32_t sumX = 0, sumY = 0;
    lgfx::touch_point_t a, b;
    for (int i = 0; i < 8; i++) {
        do {
            do {
                delay(2);
                if (millis() - t0 > 20000) return false;
            } while (!lcd.getTouchRaw(&a, 1));
            delay(10);
        } while (!lcd.getTouchRaw(&b, 1) || abs(a.x - b.x) > MAX_JITTER || abs(a.y - b.y) > MAX_JITTER);
        sumX += a.x + b.x;
        sumY += a.y + b.y;
    }
    rawX = sumX / 16;
    rawY = sumY / 16;
    return true;
}

// LovyanGFX's calibrateTouch() puts its targets on the outermost pixels, which a
// finger can't quite reach, so the mapping ends up stretched and taps near the
// edges land too far out. Here the targets are inset, and the corner values that
// setTouchCalibrate() expects are extrapolated from them. The result has the same
// format, so saved values load the same way at boot.
static bool calibrateInset(uint16_t cal[8]) {
    lcd.setRotation(0);   // setTouchCalibrate() wants values in the panel's native orientation
    const int32_t w = lcd.width(), h = lcd.height();
    const int32_t arm = 12;
    int32_t raw[4][2];
    // Same order as setTouchCalibrate(): bit 1 picks the x side, bit 0 the y side
    for (int i = 0; i < 4; i++) {
        int32_t px = (i & 2) ? w - 1 - TOUCH_CAL_INSET : TOUCH_CAL_INSET;
        int32_t py = (i & 1) ? h - 1 - TOUCH_CAL_INSET : TOUCH_CAL_INSET;
        lcd.drawFastHLine(px - arm, py, arm * 2 + 1, TFT_WHITE);
        lcd.drawFastVLine(px, py - arm, arm * 2 + 1, TFT_WHITE);
        delay(500);
        if (!readStableTouch(raw[i][0], raw[i][1])) {
            lcd.setRotation(SCREEN_ROTATION);
            return false;
        }
        lcd.fillRect(px - arm, py - arm, arm * 2 + 1, arm * 2 + 1, TFT_BLACK);
        lgfx::touch_point_t tp;
        do { delay(1); } while (lcd.getTouchRaw(&tp, 1));   // wait for release
    }
    // Bilinear fit through the four targets, evaluated at the true screen corners
    const float fx = (float)TOUCH_CAL_INSET / (w - 1 - 2 * TOUCH_CAL_INSET);
    const float fy = (float)TOUCH_CAL_INSET / (h - 1 - 2 * TOUCH_CAL_INSET);
    for (int i = 0; i < 4; i++) {
        float s = (i & 2) ? 1 + fx : -fx;
        float t = (i & 1) ? 1 + fy : -fy;
        for (int axis = 0; axis < 2; axis++) {
            float v = raw[0][axis] * (1 - s) * (1 - t) + raw[1][axis] * (1 - s) * t +
                      raw[2][axis] * s * (1 - t) + raw[3][axis] * s * t;
            cal[i * 2 + axis] = (uint16_t)constrain((int32_t)(v + 0.5f), 0, 4095);
        }
    }
    lcd.setTouchCalibrate(cal);
    lcd.setRotation(SCREEN_ROTATION);
    return true;
}
#endif

void touchCalibrate() {
#if TOUCH_ENABLED
    SpiBusGuard guard;
    if (!waitForFirstTouch()) {
        Serial.println("touch: no touch detected, calibration skipped");
        return;
    }
    uint16_t cal[8];
    lcd.fillScreen(TFT_BLACK);
    lcd.setTextColor(TFT_WHITE);
    lcd.setFont(&fonts::FreeSans12pt7b);
#if TOUCH_CAL_INSET
    lcd.drawString("Tap the center of each cross", SCREEN_W / 2, SCREEN_H / 2);
    if (!calibrateInset(cal)) {   // walked away: keep the old calibration
        Serial.println("touch: calibration not finished, nothing changed");
        return;
    }
    lcd.fillScreen(TFT_BLACK);
#else
    lcd.drawString("Tap each arrow tip", SCREEN_W / 2, SCREEN_H / 2);
    lcd.calibrateTouch(cal, TFT_WHITE, TFT_BLACK, 24);
#endif
    Preferences prefs;
    prefs.begin("touch", false);
    prefs.putBytes("cal", cal, sizeof(cal));
    prefs.end();
    touchOk = true;
    Serial.printf("touch: calibrated %u %u %u %u %u %u %u %u\n", cal[0], cal[1], cal[2], cal[3], cal[4], cal[5], cal[6], cal[7]);
    lv_obj_t *scr = lv_screen_active();
    if (scr) lv_obj_invalidate(scr);   // repaint whatever LVGL was showing
#endif
}

static void touchBegin() {
#if TOUCH_ENABLED
    Preferences prefs;
    prefs.begin("touch", true);
    uint16_t cal[8];
    bool saved = prefs.getBytes("cal", cal, sizeof(cal)) == sizeof(cal);
    prefs.end();
    if (saved && !TOUCH_FORCE_CALIBRATION) {
        lcd.setTouchCalibrate(cal);
        touchOk = true;
    } else {
        touchCalibrate();
    }
    // No LVGL pointer device: the UI reads touchReadPoint() itself (app.cpp, touchLoop) and turns
    // swipes and taps into page and Knob 4 actions, so LVGL doesn't scroll or click objects too.
#endif
}

lv_display_t *displayBegin() {
    spiBusInit();
    pinMode(PIN_TOUCH_CS, OUTPUT);
    digitalWrite(PIN_TOUCH_CS, HIGH);   // keep the touch chip off the bus until it's used

    lcd.init();
    lcd.setRotation(SCREEN_ROTATION);
    lcd.fillScreen(TFT_BLACK);

    lv_init();
    lv_tick_set_cb(tickCb);

    // Draw buffers stay in internal RAM: SPI from PSRAM is slower, and
    // two 40-line strips are only 2 x 38 KB. Images and caches go to PSRAM.
    size_t bytes = SCREEN_W * LV_BUF_LINES * sizeof(uint16_t);
    void *buf1 = heap_caps_malloc(bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    void *buf2 = heap_caps_malloc(bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);

    lv_display_t *disp = lv_display_create(SCREEN_W, SCREEN_H);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(disp, flushCb);
    lv_display_set_buffers(disp, buf1, buf2, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);

    touchBegin();
    return disp;
}

void displaySleep(bool sleep) {
    SpiBusGuard guard;
    if (sleep) lcd.sleep();
    else lcd.wakeup();
}

bool touchActive() { return touchOk; }

TouchRaw touchReadRaw() {
    TouchRaw r{false, 0, 0, 0};
#if TOUCH_ENABLED
    SpiBusGuard guard;
    lgfx::touch_point_t tp;
    if (lcd.getTouchRaw(&tp, 1)) {
        r.pressed = true;
        r.x = tp.x;
        r.y = tp.y;
        r.z = tp.size;
    }
#endif
    return r;
}

// Talks to the XPT2046 directly, skipping LovyanGFX's range filter, so a stuck
// MISO line (always 0 or 8191) can be told apart from "not pressed".
void touchRawDiag() {
#if TOUCH_ENABLED && TOUCH_RAW_DIAG
    SpiBusGuard guard;
    int misoIdle = gpio_get_level((gpio_num_t)PIN_SPI_MISO);   // level with every chip deselected

    // Y, Z1, X, Z2, then power down. Each result arrives in the two bytes after its command.
    uint8_t d[9] = {0x91, 0, 0xB1, 0, 0xD1, 0, 0xC1, 0, 0x80};
    // Internal temperature, read twice so the reference settles. Doesn't depend on
    // the panel being pressed, so a steady non-zero value means the chip is answering.
    uint8_t t[7] = {0x87, 0, 0x87, 0, 0x80, 0, 0};

    lgfx::spi::beginTransaction(SPI2_HOST, TOUCH_SPI_HZ, 0);
    lgfx::gpio_lo(PIN_TOUCH_CS);
    lgfx::spi::readBytes(SPI2_HOST, d, sizeof(d));
    lgfx::gpio_hi(PIN_TOUCH_CS);
    lgfx::gpio_lo(PIN_TOUCH_CS);
    lgfx::spi::readBytes(SPI2_HOST, t, sizeof(t));
    lgfx::gpio_hi(PIN_TOUCH_CS);
    lgfx::spi::endTransaction(SPI2_HOST);

    Serial.printf("RAW miso_idle=%d x=%d y=%d z1=%d z2=%d temp=%d\n", misoIdle,
                  (d[5] << 8 | d[6]) >> 3, (d[1] << 8 | d[2]) >> 3,
                  (d[3] << 8 | d[4]) >> 3, (d[7] << 8 | d[8]) >> 3,
                  (t[3] << 8 | t[4]) >> 3);

    // Same frames again, clocked by hand with the SPI peripheral out of the path.
    // If these respond to presses but the RAW line doesn't, the wiring and chip are
    // fine and the problem is how the SPI peripheral is being used.
    uint32_t dmaConf = REG_READ(SPI_DMA_CONF_REG(2));   // SPI2_HOST is SPI port 2
    uint8_t bd[9] = {0x91, 0, 0xB1, 0, 0xD1, 0, 0xC1, 0, 0x80};
    uint8_t bt[7] = {0x87, 0, 0x87, 0, 0x80, 0, 0};
    pinMode(PIN_SPI_SCK, OUTPUT);
    pinMode(PIN_SPI_MOSI, OUTPUT);
    pinMode(PIN_SPI_MISO, INPUT);
    digitalWrite(PIN_SPI_SCK, LOW);
    auto xfer = [](uint8_t *buf, size_t len) {
        digitalWrite(PIN_TOUCH_CS, LOW);
        delayMicroseconds(2);
        for (size_t i = 0; i < len; i++) {
            uint8_t in = 0;
            for (uint8_t mask = 0x80; mask; mask >>= 1) {
                digitalWrite(PIN_SPI_MOSI, (buf[i] & mask) ? HIGH : LOW);
                delayMicroseconds(2);
                digitalWrite(PIN_SPI_SCK, HIGH);
                delayMicroseconds(2);
                if (digitalRead(PIN_SPI_MISO)) in |= mask;
                digitalWrite(PIN_SPI_SCK, LOW);
            }
            buf[i] = in;
        }
        digitalWrite(PIN_TOUCH_CS, HIGH);
    };
    xfer(bd, sizeof(bd));
    xfer(bt, sizeof(bt));
    // Hand the pins back to the SPI peripheral so the display keeps working
    pinMatrixOutAttach(PIN_SPI_SCK, FSPICLK_OUT_IDX, false, false);
    pinMatrixOutAttach(PIN_SPI_MOSI, FSPID_OUT_IDX, false, false);
    pinMatrixInAttach(PIN_SPI_MISO, FSPIQ_IN_IDX, false);

    Serial.printf("BB x=%d y=%d z1=%d z2=%d temp=%d dma=0x%08lx\n",
                  (bd[5] << 8 | bd[6]) >> 3, (bd[1] << 8 | bd[2]) >> 3,
                  (bd[3] << 8 | bd[4]) >> 3, (bd[7] << 8 | bd[8]) >> 3,
                  (bt[3] << 8 | bt[4]) >> 3, (unsigned long)dmaConf);
#endif
}

bool touchReadPoint(int16_t &x, int16_t &y) {
    if (!touchOk) return false;
    SpiBusGuard guard;
    int32_t tx, ty;
    if (!lcd.getTouch(&tx, &ty)) return false;
    x = tx;
    y = ty;
    return true;
}
