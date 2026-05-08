#pragma once

#include <array>
#include <cstdint>

#include "esp_err.h"

enum class AngleUnit : uint8_t {
    Radian,
    Degree,
    Grad,
};

enum class DisplayFormat : uint8_t {
    Auto,
    Fixed,
    Scientific,
    Engineering,
};

enum class ComplexMode : uint8_t {
    RealOnly,
    AllowComplex,
};

enum class SettingKey : uint16_t {
    AngleUnit,
    ExactMode,
    DecimalPrecision,
    DisplayFormat,
    ComplexMode,
    MaxComputeMs,
    IntegralToleranceExp,
    OdeToleranceExp,
};

enum class SettingValueType : uint8_t {
    Bool,
    Int,
    Choice,
};

struct SettingDescriptor {
    SettingKey key;
    SettingValueType type;
    const char *name;
    int32_t default_value;
    int32_t min_value;
    int32_t max_value;
};

struct SettingsSnapshot {
    AngleUnit angle_unit = AngleUnit::Radian;
    bool exact_mode = true;
    int32_t decimal_precision = 50;
    DisplayFormat display_format = DisplayFormat::Auto;
    ComplexMode complex_mode = ComplexMode::RealOnly;
    uint32_t max_compute_ms = 30000;
    int32_t integral_tolerance_exp = -30;
    int32_t ode_tolerance_exp = -20;
    uint32_t revision = 0;
};

class SettingsStore {
public:
    static const SettingDescriptor *descriptors();
    static std::size_t descriptor_count();
    static esp_err_t save_snapshot(const SettingsSnapshot &settings);

    void reset_defaults();
    esp_err_t load();
    esp_err_t save_if_dirty();
    [[nodiscard]] SettingsSnapshot snapshot() const;
    [[nodiscard]] bool dirty() const;
    void mark_saved();

    void set_exact_mode(bool enabled);
    void toggle_exact_mode();
    void set_angle_unit(AngleUnit unit);
    void set_decimal_precision(int32_t digits);

private:
    [[nodiscard]] bool apply_snapshot(const SettingsSnapshot &settings);

    SettingsSnapshot settings_ {};
    bool dirty_ = false;
};
