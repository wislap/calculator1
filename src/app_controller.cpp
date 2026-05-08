#include "app_controller.h"

#include <cstddef>
#include <cstring>
#include <string_view>

#include "app_config.h"
#include "app_state.hpp"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "keymap.h"
#include "ssd1306.h"

namespace {

constexpr const char *TAG = "app_controller";

template <typename T>
class FreeRtosQueue {
public:
    FreeRtosQueue() = default;
    ~FreeRtosQueue()
    {
        reset();
    }

    FreeRtosQueue(const FreeRtosQueue &) = delete;
    FreeRtosQueue &operator=(const FreeRtosQueue &) = delete;

    [[nodiscard]] bool create(size_t depth)
    {
        reset();
        handle_ = xQueueCreate(depth, sizeof(T));
        return handle_ != nullptr;
    }

    void reset()
    {
        if (handle_ != nullptr) {
            vQueueDelete(handle_);
            handle_ = nullptr;
        }
    }

    [[nodiscard]] bool ready() const
    {
        return handle_ != nullptr;
    }

    [[nodiscard]] bool send(const T &value, TickType_t ticks = 0) const
    {
        return handle_ != nullptr && xQueueSend(handle_, &value, ticks) == pdTRUE;
    }

    [[nodiscard]] bool send_from_isr(const T &value, BaseType_t *woken) const
    {
        return handle_ != nullptr && xQueueSendFromISR(handle_, &value, woken) == pdTRUE;
    }

    [[nodiscard]] bool overwrite(const T &value) const
    {
        return handle_ != nullptr && xQueueOverwrite(handle_, &value) == pdTRUE;
    }

    [[nodiscard]] bool receive(T &value, TickType_t ticks) const
    {
        return handle_ != nullptr && xQueueReceive(handle_, &value, ticks) == pdTRUE;
    }

private:
    QueueHandle_t handle_ = nullptr;
};

FreeRtosQueue<input_event_t> input_queue;
FreeRtosQueue<display_model_t> display_queue;
struct PersistRequest {
    SettingsSnapshot settings;
    SymbolSnapshot symbols;
};

FreeRtosQueue<PersistRequest> storage_queue;
TaskHandle_t controller_task;
TaskHandle_t display_task;
TaskHandle_t storage_task;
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
    if (!display_queue.ready()) {
        return;
    }

    (void)display_queue.overwrite(state.display());
}

void request_storage_save()
{
    if (!storage_queue.ready()) {
        return;
    }

    PersistRequest request {};
    request.settings = state.settings();
    request.symbols = state.symbols();
    (void)storage_queue.overwrite(request);
}

void display_main(void *)
{
    ESP_LOGI(TAG, "display task started on core %d", xPortGetCoreID());

    display_model_t model {};
    while (true) {
        if (!display_queue.receive(model, portMAX_DELAY)) {
            continue;
        }

        esp_err_t err = ssd1306_render_model(&model);
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            ESP_LOGW(TAG, "display render failed: %s", esp_err_to_name(err));
        }
    }
}

void storage_main(void *)
{
    ESP_LOGI(TAG, "storage task started on core %d", xPortGetCoreID());

    PersistRequest request {};
    while (true) {
        if (!storage_queue.receive(request, portMAX_DELAY)) {
            continue;
        }

        vTaskDelay(pdMS_TO_TICKS(APP_STORAGE_SAVE_DELAY_MS));
        PersistRequest latest = request;
        while (storage_queue.receive(latest, 0)) {
            request = latest;
        }

        esp_err_t settings_err = SettingsStore::save_snapshot(request.settings);
        esp_err_t symbols_err = SymbolStore::save_snapshot(request.symbols);
        if (settings_err != ESP_OK) {
            ESP_LOGW(TAG, "settings save failed: %s", esp_err_to_name(settings_err));
        }
        if (symbols_err != ESP_OK) {
            ESP_LOGW(TAG, "symbols save failed: %s", esp_err_to_name(symbols_err));
        }
    }
}

bool apply_control_key(const char *label, key_event_type_t type)
{
    if (type != KEY_EVENT_CLICK && type != KEY_EVENT_DOWN) {
        return false;
    }

    if (std::strcmp(label, "MODE") == 0) {
        state.toggle_mode();
    } else if (std::strcmp(label, "KEYMAP") == 0) {
        state.toggle_keymap();
    } else if (std::strcmp(label, "EXACT") == 0) {
        state.toggle_exact_mode();
        return true;
    }
    return false;
}

void handle_key_event(const input_event_t &event)
{
    const char *label = keymap_label(event.row, event.col);
    const bool needs_save = apply_control_key(label, event.key_type);
    state.show_key(std::string_view(label), event.row, event.col, is_pressed_event(event.key_type));
    ESP_LOGI(TAG, "input key type=%d row=%d col=%d label=%s mode=%d exact=%d",
             event.key_type, event.row, event.col, label, state.mode(), state.exact_mode());
    request_display_render();
    if (needs_save) {
        request_storage_save();
    }
}

void handle_release_all()
{
    state.show_release_all();
    ESP_LOGI(TAG, "all keys released");
    request_display_render();
}

void controller_main(void *)
{
    ESP_LOGI(TAG, "controller task started on core %d", xPortGetCoreID());
    esp_err_t err = state.initialize();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "app state initialized with storage fallback: %s", esp_err_to_name(err));
    }
    state.show_boot();
    request_display_render();

    input_event_t event {};
    while (true) {
        if (!input_queue.receive(event, portMAX_DELAY)) {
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
    if (input_queue.ready()) {
        return ESP_OK;
    }

    if (!input_queue.create(APP_INPUT_QUEUE_DEPTH)) {
        return ESP_ERR_NO_MEM;
    }
    if (!display_queue.create(APP_DISPLAY_QUEUE_DEPTH)) {
        input_queue.reset();
        return ESP_ERR_NO_MEM;
    }
    if (!storage_queue.create(APP_STORAGE_QUEUE_DEPTH)) {
        display_queue.reset();
        input_queue.reset();
        return ESP_ERR_NO_MEM;
    }

    BaseType_t ok = xTaskCreatePinnedToCore(
        storage_main,
        "storage/save",
        APP_STORAGE_STACK_WORDS,
        nullptr,
        APP_STORAGE_PRIORITY,
        &storage_task,
        COMPUTE_CORE_ID);
    if (ok != pdPASS) {
        storage_queue.reset();
        display_queue.reset();
        input_queue.reset();
        return ESP_ERR_NO_MEM;
    }

    ok = xTaskCreatePinnedToCore(
        display_main,
        "control/display",
        APP_DISPLAY_STACK_WORDS,
        nullptr,
        APP_DISPLAY_PRIORITY,
        &display_task,
        CONTROL_CORE_ID);
    if (ok != pdPASS) {
        vTaskDelete(storage_task);
        storage_task = nullptr;
        storage_queue.reset();
        display_queue.reset();
        input_queue.reset();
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
        vTaskDelete(storage_task);
        input_queue.reset();
        display_queue.reset();
        storage_queue.reset();
        display_task = nullptr;
        storage_task = nullptr;
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

extern "C" esp_err_t app_controller_post_input(const input_event_t *event)
{
    if (event == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!input_queue.ready()) {
        return ESP_ERR_INVALID_STATE;
    }

    return input_queue.send(*event) ? ESP_OK : ESP_ERR_TIMEOUT;
}

extern "C" esp_err_t app_controller_post_input_from_isr(const input_event_t *event, int *higher_priority_task_woken)
{
    if (event == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!input_queue.ready()) {
        return ESP_ERR_INVALID_STATE;
    }

    BaseType_t woken = pdFALSE;
    const bool ok = input_queue.send_from_isr(*event, &woken);
    if (higher_priority_task_woken != nullptr) {
        *higher_priority_task_woken = woken == pdTRUE ? 1 : 0;
    }
    return ok ? ESP_OK : ESP_ERR_TIMEOUT;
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
