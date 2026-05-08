#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    KEY_EVENT_DOWN = 1,
    KEY_EVENT_UP = 2,
    KEY_EVENT_CLICK = 3,
} key_event_type_t;

esp_err_t key_event_handle(key_event_type_t type, int row, int col);
void key_event_release_all(void);

#ifdef __cplusplus
}
#endif
