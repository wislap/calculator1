#pragma once

#include "esp_err.h"
#include "input_event.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t app_controller_init(void);
esp_err_t app_controller_post_input(const input_event_t *event);
esp_err_t app_controller_post_input_from_isr(const input_event_t *event, int *higher_priority_task_woken);
esp_err_t app_controller_post_key(input_source_t source, key_event_type_t type, int row, int col);
esp_err_t app_controller_post_release_all(input_source_t source);

#ifdef __cplusplus
}
#endif
