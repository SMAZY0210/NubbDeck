// mbedTLS (HTTPS for the weather and the calendar) allocates its memory in internal RAM by
// default: two 16 KB record buffers plus the handshake's working memory for every connection.
// With Wi-Fi, Bluetooth and the screen buffers there, the largest free block can drop below what
// a connection needs, and every fetch then fails ("HTTP -1"). Blocks of 1 KB or more go to PSRAM
// instead; small ones stay internal, each falling back to the other heap when one is full.
#include "tls_mem.h"
#include <esp_heap_caps.h>
#include <mbedtls/platform.h>
#include <string.h>

static const size_t PSRAM_FROM = 1024;

static void *tlsCalloc(size_t n, size_t size) {
    size_t bytes = n * size;
    if (size && bytes / size != n) return nullptr;   // overflow
    void *p = nullptr;
    if (bytes >= PSRAM_FROM) p = heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = heap_caps_calloc(n, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!p) p = heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p;
}

static void tlsFree(void *p) { heap_caps_free(p); }   // either heap

void tlsMemBegin() { mbedtls_platform_set_calloc_free(tlsCalloc, tlsFree); }
