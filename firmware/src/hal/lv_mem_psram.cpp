// LVGL allocator (LV_STDLIB_CUSTOM): small blocks in fast internal RAM,
// anything 1 KB or larger in PSRAM. Falls back to the other heap if one is full.
#include <lvgl.h>
#include <esp_heap_caps.h>
#include <string.h>

static const size_t PSRAM_THRESHOLD = 1024;

extern "C" {

void lv_mem_init(void) {}
void lv_mem_deinit(void) {}
lv_mem_pool_t lv_mem_add_pool(void *, size_t) { return nullptr; }
void lv_mem_remove_pool(lv_mem_pool_t) {}

void *lv_malloc_core(size_t size) {
    void *p = nullptr;
    if (size >= PSRAM_THRESHOLD) p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!p) p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p;
}

void *lv_realloc_core(void *p, size_t new_size) {
    uint32_t caps = new_size >= PSRAM_THRESHOLD ? MALLOC_CAP_SPIRAM : MALLOC_CAP_INTERNAL;
    void *n = heap_caps_realloc(p, new_size, caps | MALLOC_CAP_8BIT);
    if (!n) n = heap_caps_realloc(p, new_size, MALLOC_CAP_8BIT);
    return n;
}

void lv_free_core(void *p) { heap_caps_free(p); }

void lv_mem_monitor_core(lv_mem_monitor_t *mon) {
    memset(mon, 0, sizeof(*mon));
    mon->free_size = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    mon->free_biggest_size = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    mon->total_size = heap_caps_get_total_size(MALLOC_CAP_8BIT);
}

lv_result_t lv_mem_test_core(void) {
    return heap_caps_check_integrity_all(true) ? LV_RESULT_OK : LV_RESULT_INVALID;
}

}
