#include "key_event.h"

#include <stdbool.h>

#include "app_controller.h"
#include "esp_log.h"
#include "keymap.h"

static const char *TAG = "key_event";
static bool pressed[4][12];

static esp_err_t handle_transition(int row, int col, bool is_pressed)
{
    if (!keymap_valid_position(row, col)) {
        ESP_LOGW(TAG, "invalid key position: row=%d col=%d", row, col);
        return ESP_ERR_INVALID_ARG;
    }

    bool *slot = &pressed[row - 1][col - 1];
    if (*slot == is_pressed) {
        ESP_LOGD(TAG, "duplicate key %s row=%d col=%d", is_pressed ? "down" : "up", row, col);
        return ESP_OK;
    }
    *slot = is_pressed;

    const char *label = keymap_label(row, col);
    ESP_LOGI(TAG, "key %s row=%d col=%d label=%s", is_pressed ? "down" : "up", row, col, label);

    esp_err_t err = app_controller_post_key(INPUT_SOURCE_BLE, is_pressed ? KEY_EVENT_DOWN : KEY_EVENT_UP, row, col);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "post key event failed: %s", esp_err_to_name(err));
        *slot = !is_pressed;
        return err;
    }

    return ESP_OK;
}

esp_err_t key_event_handle(key_event_type_t type, int row, int col)
{
    switch (type) {
    case KEY_EVENT_DOWN:
        return handle_transition(row, col, true);
    case KEY_EVENT_UP:
        return handle_transition(row, col, false);
    case KEY_EVENT_CLICK:
        ESP_ERROR_CHECK_WITHOUT_ABORT(handle_transition(row, col, true));
        return handle_transition(row, col, false);
    default:
        ESP_LOGW(TAG, "invalid key event type: %d", type);
        return ESP_ERR_INVALID_ARG;
    }
}

void key_event_release_all(void)
{
    for (int row = 1; row <= 4; ++row) {
        for (int col = 1; col <= 12; ++col) {
            if (pressed[row - 1][col - 1]) {
                ESP_ERROR_CHECK_WITHOUT_ABORT(handle_transition(row, col, false));
            }
        }
    }
    ESP_ERROR_CHECK_WITHOUT_ABORT(app_controller_post_release_all(INPUT_SOURCE_BLE));
}
