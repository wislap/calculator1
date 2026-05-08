#pragma once

#include <string_view>

#include "esp_err.h"
#include "compute_context.hpp"
#include "display_model.h"
#include "settings_store.hpp"
#include "symbol_store.hpp"

class AppState {
public:
    esp_err_t initialize();

    [[nodiscard]] display_mode_t mode() const;
    [[nodiscard]] const SettingsSnapshot &settings() const;
    [[nodiscard]] SymbolSnapshot symbols() const;
    [[nodiscard]] const display_model_t &display() const;
    [[nodiscard]] bool exact_mode() const;

    void toggle_mode();
    void toggle_keymap();
    void toggle_exact_mode();
    void show_boot();
    void show_key(std::string_view label, int row, int col, bool pressed);
    void show_release_all();

    [[nodiscard]] ComputeContext make_compute_context(std::string_view expression);

private:
    display_mode_t mode_ = DISPLAY_MODE_CALC;
    SettingsStore settings_store_;
    SymbolStore symbol_store_;
    SettingsSnapshot settings_snapshot_ {};
    display_model_t display_ {};
    uint32_t next_request_id_ = 1;
};
