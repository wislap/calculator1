#pragma once

#include <stdint.h>

#include "key_event.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    INPUT_SOURCE_BLE = 1,
    INPUT_SOURCE_PHYSICAL = 2,
    INPUT_SOURCE_SYSTEM = 3,
} input_source_t;

typedef enum {
    INPUT_EVENT_KEY = 1,
    INPUT_EVENT_RELEASE_ALL = 2,
} input_event_kind_t;

typedef struct {
    input_event_kind_t kind;
    input_source_t source;
    key_event_type_t key_type;
    int row;
    int col;
    uint32_t timestamp_ms;
} input_event_t;

#ifdef __cplusplus
}
#endif
