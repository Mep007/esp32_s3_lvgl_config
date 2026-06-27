#pragma once

#include <stddef.h>
#include "esp_heap_caps.h"

static inline void *lvgl_heap_malloc(size_t size)
{
    return heap_caps_malloc_prefer(size,
                                   2,
                                   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT,
                                   MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

static inline void lvgl_heap_free(void *ptr)
{
    heap_caps_free(ptr);
}

static inline void *lvgl_heap_realloc(void *ptr, size_t size)
{
    return heap_caps_realloc_prefer(ptr,
                                    size,
                                    2,
                                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT,
                                    MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

#define LV_MEM_CUSTOM_ALLOC   lvgl_heap_malloc
#define LV_MEM_CUSTOM_FREE    lvgl_heap_free
#define LV_MEM_CUSTOM_REALLOC lvgl_heap_realloc
