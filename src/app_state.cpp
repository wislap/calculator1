#include "app_state.hpp"

#include "esp_log.h"

namespace {

constexpr const char *TAG = "app_state";

} // namespace

esp_err_t AppState::initialize()
{
    esp_err_t settings_err = settings_store_.load();
    if (settings_err != ESP_OK) {
        ESP_LOGW(TAG, "settings load failed, using defaults: %s", esp_err_to_name(settings_err));
        settings_store_.reset_defaults();
    }

    esp_err_t symbols_err = symbol_store_.load();
    if (symbols_err != ESP_OK) {
        ESP_LOGW(TAG, "symbols load failed, using defaults: %s", esp_err_to_name(symbols_err));
        symbol_store_.reset_defaults();
    }

    settings_snapshot_ = settings_store_.snapshot();
    mode_ = DISPLAY_MODE_CALC;
    display_model_set_boot(&display_);
    return settings_err == ESP_OK ? symbols_err : settings_err;
}

display_mode_t AppState::mode() const
{
    return mode_;
}

const SettingsSnapshot &AppState::settings() const
{
    return settings_snapshot_;
}

SymbolSnapshot AppState::symbols() const
{
    return symbol_store_.snapshot();
}

const display_model_t &AppState::display() const
{
    return display_;
}

bool AppState::exact_mode() const
{
    return settings_snapshot_.exact_mode;
}

void AppState::toggle_mode()
{
    mode_ = mode_ == DISPLAY_MODE_CALC ? DISPLAY_MODE_SETTINGS : DISPLAY_MODE_CALC;
}

void AppState::toggle_keymap()
{
    mode_ = mode_ == DISPLAY_MODE_KEYMAP ? DISPLAY_MODE_CALC : DISPLAY_MODE_KEYMAP;
}

void AppState::toggle_exact_mode()
{
    settings_store_.toggle_exact_mode();
    settings_snapshot_ = settings_store_.snapshot();
}

void AppState::show_boot()
{
    display_model_set_boot(&display_);
}

void AppState::show_key(std::string_view label, int row, int col, bool pressed)
{
    display_model_set_key_text(&display_, mode_, settings_snapshot_.exact_mode, label, row, col, pressed);
}

void AppState::show_release_all()
{
    display_model_set_release_all(&display_, mode_, settings_snapshot_.exact_mode);
}

ComputeContext AppState::make_compute_context(std::string_view expression)
{
    ComputeContext context {};
    context.request_id = next_request_id_++;
    context.expression.assign(expression);
    context.settings = settings_store_.snapshot();
    context.symbols = symbol_store_.snapshot();
    return context;
}
