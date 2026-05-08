#include "key_event.h"

#include <array>

#include "app_controller.h"
#include "esp_log.h"
#include "keymap.h"

namespace {

constexpr const char *TAG = "key_event";

class InputState {
public:
    esp_err_t handle_transition(int row, int col, bool pressed)
    {
        if (!keymap_valid_position(row, col)) {
            ESP_LOGW(TAG, "invalid key position: row=%d col=%d", row, col);
            return ESP_ERR_INVALID_ARG;
        }

        bool &slot = pressed_[static_cast<size_t>(row - 1)][static_cast<size_t>(col - 1)];
        if (slot == pressed) {
            ESP_LOGD(TAG, "duplicate key %s row=%d col=%d", pressed ? "down" : "up", row, col);
            return ESP_OK;
        }
        slot = pressed;

        const char *label = keymap_label(row, col);
        ESP_LOGI(TAG, "key %s row=%d col=%d label=%s", pressed ? "down" : "up", row, col, label);

        const key_event_type_t type = pressed ? KEY_EVENT_DOWN : KEY_EVENT_UP;
        esp_err_t err = app_controller_post_key(INPUT_SOURCE_BLE, type, row, col);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "post key event failed: %s", esp_err_to_name(err));
            slot = !pressed;
            return err;
        }

        return ESP_OK;
    }

    void release_all()
    {
        for (size_t row = 0; row < pressed_.size(); ++row) {
            for (size_t col = 0; col < pressed_[row].size(); ++col) {
                if (pressed_[row][col]) {
                    ESP_ERROR_CHECK_WITHOUT_ABORT(
                        handle_transition(static_cast<int>(row + 1), static_cast<int>(col + 1), false));
                }
            }
        }
    }

private:
    std::array<std::array<bool, 12>, 4> pressed_ {};
};

InputState input_state;

} // namespace

extern "C" esp_err_t key_event_handle(key_event_type_t type, int row, int col)
{
    switch (type) {
    case KEY_EVENT_DOWN:
        return input_state.handle_transition(row, col, true);
    case KEY_EVENT_UP:
        return input_state.handle_transition(row, col, false);
    case KEY_EVENT_CLICK:
        ESP_ERROR_CHECK_WITHOUT_ABORT(input_state.handle_transition(row, col, true));
        return input_state.handle_transition(row, col, false);
    default:
        ESP_LOGW(TAG, "invalid key event type: %d", type);
        return ESP_ERR_INVALID_ARG;
    }
}

extern "C" void key_event_release_all(void)
{
    input_state.release_all();
    ESP_ERROR_CHECK_WITHOUT_ABORT(app_controller_post_release_all(INPUT_SOURCE_BLE));
}
