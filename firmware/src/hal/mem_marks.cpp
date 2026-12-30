#include "mem_marks.h"
#include <esp_heap_caps.h>
#include "safe_serial.h"   // Serial that never waits (see the header)

struct Mark { const char *label; uint32_t freeInternal, bigInternal, freePsram, at; };
static const int MAX_MARKS = 24;
static Mark marks[MAX_MARKS];
static int count = 0;

void memMark(const char *label) {
    Mark m{label, (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
           (uint32_t)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (uint32_t)millis()};
    if (count < MAX_MARKS) marks[count++] = m;
    else marks[MAX_MARKS - 1] = m;   // full: keep the latest in the last slot
}

void memMarksPrint() {
    uint32_t prev = 0;
    for (int i = 0; i < count; i++) {
        const Mark &m = marks[i];
        long used = i ? (long)prev - (long)m.freeInternal : 0;
        Serial.printf("mem: %6.1f s  %-22s internal %3u KB free (biggest %3u)  %+5.1f KB  PSRAM %u KB free\n", m.at / 1000.0f, m.label,
                      (unsigned)(m.freeInternal / 1024), (unsigned)(m.bigInternal / 1024), -used / 1024.0f, (unsigned)(m.freePsram / 1024));
        prev = m.freeInternal;
    }
    Serial.printf("mem: now                          internal %3u KB free (biggest %3u)\n", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                  (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024));
}
