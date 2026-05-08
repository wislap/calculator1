#include "app_controller.h"

#include <cstring>

#include "app_config.h"
#include "display_model.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "keymap.h"
#include "ssd1306.h"

namespace {

constexpr const char *TAG = "app_controller";

struct AppSettings {
    bool exact_mode = true;
};

struct AppState {
    display_mode_t mode = DISPLAY_MODE_CALC;
    AppSettings settings;
    display_model_t display {};
};

QueueHandle_t input_queue;
QueueHandle_t display_queue;
TaskHandle_t controller_task;
TaskHandle_t display_task;
AppState state;

uint32_t now_ms()
{
    return static_cast<uint32_t>(esp_timer_get_time() / 1000ULL);
}

bool is_pressed_event(key_event_type_t type)
{
    return type == KEY_EVENT_DOWN || type == KEY_EVENT_CLICK;
}

void request_display_render()
{
    if (display_queue == nullptr) {
        return;
    }

    xQueueOverwrite(display_queue, &state.display);
}

void display_main(void *)
{
    ESP_LOGI(TAG, "display task started on core %d", xPortGetCoreID());

    display_model_t model {};
    while (true) {
        if (xQueueReceive(display_queue, &model, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        esp_err_t err = ssd1306_render_model(&model);
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            ESP_LOGW(TAG, "display render failed: %s", esp_err_to_name(err));
        }
    }
}

void apply_control_key(const char *label, key_event_type_t type)
{
    if (type != KEY_EVENT_CLICK && type != KEY_EVENT_DOWN) {
        return;
    }

    if (std::strcmp(label, "MODE") == 0) {
        state.mode = state.mode == DISPLAY_MODE_CALC ? DISPLAY_MODE_SETTINGS : DISPLAY_MODE_CALC;
    } else if (std::strcmp(label, "KEYMAP") == 0) {
        state.mode = state.mode == DISPLAY_MODE_KEYMAP ? DISPLAY_MODE_CALC : DISPLAY_MODE_KEYMAP;
    } else if (std::strcmp(label, "EXACT") == 0) {
        state.settings.exact_mode = !state.settings.exact_mode;
    }
}

void handle_key_event(const input_event_t &event)
{
    const char *label = keymap_label(event.row, event.col);
    apply_control_key(label, event.key_type);
    display_model_set_key(&state.display, state.mode, state.settings.exact_mode,
                          label, event.row, event.col, is_pressed_event(event.key_type));
    ESP_LOGI(TAG, "input key type=%d row=%d col=%d label=%s mode=%d exact=%d",
             event.key_type, event.row, event.col, label, state.mode, state.settings.exact_mode);
    request_display_render();
}

void handle_release_all()
{
    display_model_set_release_all(&state.display, state.mode, state.settings.exact_mode);
    ESP_LOGI(TAG, "all keys released");
    request_display_render();
}

void controller_main(void *)
{
    ESP_LOGI(TAG, "controller task started on core %d", xPortGetCoreID());
    display_model_set_boot(&state.display);
    request_display_render();

    input_event_t event {};
    while (true) {
        if (xQueueReceive(input_queue, &event, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        switch (event.kind) {
        case INPUT_EVENT_KEY:
            handle_key_event(event);
            break;
        case INPUT_EVENT_RELEASE_ALL:
            handle_release_all();
            break;
        default:
            ESP_LOGW(TAG, "unknown input event kind=%d", event.kind);
            break;
        }
    }
}

} // namespace

extern "C" esp_err_t app_controller_init(void)
{
    if (input_queue != nullptr) {
        return ESP_OK;
    }

    input_queue = xQueueCreate(APP_INPUT_QUEUE_DEPTH, sizeof(input_event_t));
    if (input_queue == nullptr) {
        return ESP_ERR_NO_MEM;
    }
    display_queue = xQueueCreate(APP_DISPLAY_QUEUE_DEPTH, sizeof(display_model_t));
    if (display_queue == nullptr) {
        vQueueDelete(input_queue);
        input_queue = nullptr;
        return ESP_ERR_NO_MEM;
    }

    BaseType_t ok = xTaskCreatePinnedToCore(
        display_main,
        "control/display",
        APP_DISPLAY_STACK_WORDS,
        nullptr,
        APP_DISPLAY_PRIORITY,
        &display_task,
        CONTROL_CORE_ID);
    if (ok != pdPASS) {
        vQueueDelete(display_queue);
        vQueueDelete(input_queue);
        display_queue = nullptr;
        input_queue = nullptr;
        return ESP_ERR_NO_MEM;
    }

    ok = xTaskCreatePinnedToCore(
        controller_main,
        "control/app",
        APP_CONTROLLER_STACK_WORDS,
        nullptr,
        APP_CONTROLLER_PRIORITY,
        &controller_task,
        CONTROL_CORE_ID);
    if (ok != pdPASS) {
        vTaskDelete(display_task);
        vQueueDelete(input_queue);
        vQueueDelete(display_queue);
        input_queue = nullptr;
        display_queue = nullptr;
        display_task = nullptr;
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

extern "C" esp_err_t app_controller_post_input(const input_event_t *event)
{
    if (event == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    if (input_queue == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }

    BaseType_t ok = xQueueSend(input_queue, event, 0);
    return ok == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

extern "C" esp_err_t app_controller_post_input_from_isr(const input_event_t *event, int *higher_priority_task_woken)
{
    if (event == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    if (input_queue == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }

    BaseType_t woken = pdFALSE;
    BaseType_t ok = xQueueSendFromISR(input_queue, event, &woken);
    if (higher_priority_task_woken != nullptr) {
        *higher_priority_task_woken = woken == pdTRUE ? 1 : 0;
    }
    return ok == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}

extern "C" esp_err_t app_controller_post_key(input_source_t source, key_event_type_t type, int row, int col)
{
    input_event_t event {};
    event.kind = INPUT_EVENT_KEY;
    event.source = source;
    event.key_type = type;
    event.row = row;
    event.col = col;
    event.timestamp_ms = now_ms();
    return app_controller_post_input(&event);
}

extern "C" esp_err_t app_controller_post_release_all(input_source_t source)
{
    input_event_t event {};
    event.kind = INPUT_EVENT_RELEASE_ALL;
    event.source = source;
    event.timestamp_ms = now_ms();
    return app_controller_post_input(&event);
}
