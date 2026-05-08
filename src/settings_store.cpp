#include "settings_store.hpp"

#include <array>
#include "nvs.h"

namespace {

constexpr const char *NVS_NAMESPACE = "calc_app";
constexpr const char *NVS_KEY = "settings";
constexpr uint32_t SETTINGS_MAGIC = 0x43535447; // CSTG
constexpr uint16_t SETTINGS_VERSION = 1;

constexpr std::array<SettingDescriptor, 8> DESCRIPTORS {{
    {SettingKey::AngleUnit, SettingValueType::Choice, "angle_unit", 0, 0, 2},
    {SettingKey::ExactMode, SettingValueType::Bool, "exact_mode", 1, 0, 1},
    {SettingKey::DecimalPrecision, SettingValueType::Int, "decimal_precision", 50, 10, 200},
    {SettingKey::DisplayFormat, SettingValueType::Choice, "display_format", 0, 0, 3},
    {SettingKey::ComplexMode, SettingValueType::Choice, "complex_mode", 0, 0, 1},
    {SettingKey::MaxComputeMs, SettingValueType::Int, "max_compute_ms", 30000, 1000, 300000},
    {SettingKey::IntegralToleranceExp, SettingValueType::Int, "integral_tolerance_exp", -30, -100, -3},
    {SettingKey::OdeToleranceExp, SettingValueType::Int, "ode_tolerance_exp", -20, -100, -3},
}};

int32_t clamp_int(int32_t value, int32_t min, int32_t max)
{
    if (value < min) {
        return min;
    }
    if (value > max) {
        return max;
    }
    return value;
}

struct SettingsBlob {
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    uint8_t angle_unit;
    uint8_t exact_mode;
    uint8_t display_format;
    uint8_t complex_mode;
    int32_t decimal_precision;
    uint32_t max_compute_ms;
    int32_t integral_tolerance_exp;
    int32_t ode_tolerance_exp;
    uint32_t revision;
};

SettingsBlob make_blob(const SettingsSnapshot &settings)
{
    SettingsBlob blob {};
    blob.magic = SETTINGS_MAGIC;
    blob.version = SETTINGS_VERSION;
    blob.size = sizeof(SettingsBlob);
    blob.angle_unit = static_cast<uint8_t>(settings.angle_unit);
    blob.exact_mode = settings.exact_mode ? 1 : 0;
    blob.display_format = static_cast<uint8_t>(settings.display_format);
    blob.complex_mode = static_cast<uint8_t>(settings.complex_mode);
    blob.decimal_precision = settings.decimal_precision;
    blob.max_compute_ms = settings.max_compute_ms;
    blob.integral_tolerance_exp = settings.integral_tolerance_exp;
    blob.ode_tolerance_exp = settings.ode_tolerance_exp;
    blob.revision = settings.revision;
    return blob;
}

} // namespace

const SettingDescriptor *SettingsStore::descriptors()
{
    return DESCRIPTORS.data();
}

std::size_t SettingsStore::descriptor_count()
{
    return DESCRIPTORS.size();
}

esp_err_t SettingsStore::save_snapshot(const SettingsSnapshot &settings)
{
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }

    const SettingsBlob blob = make_blob(settings);
    err = nvs_set_blob(handle, NVS_KEY, &blob, sizeof(blob));
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err;
}

void SettingsStore::reset_defaults()
{
    settings_ = SettingsSnapshot {};
    dirty_ = false;
}

esp_err_t SettingsStore::load()
{
    reset_defaults();

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_OK;
    }
    if (err != ESP_OK) {
        return err;
    }

    SettingsBlob blob {};
    size_t len = sizeof(blob);
    err = nvs_get_blob(handle, NVS_KEY, &blob, &len);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_OK;
    }
    if (err != ESP_OK) {
        return err;
    }
    if (len != sizeof(blob) || blob.magic != SETTINGS_MAGIC || blob.version != SETTINGS_VERSION ||
        blob.size != sizeof(SettingsBlob)) {
        return ESP_ERR_INVALID_VERSION;
    }

    SettingsSnapshot loaded {};
    loaded.angle_unit = static_cast<AngleUnit>(blob.angle_unit);
    loaded.exact_mode = blob.exact_mode != 0;
    loaded.display_format = static_cast<DisplayFormat>(blob.display_format);
    loaded.complex_mode = static_cast<ComplexMode>(blob.complex_mode);
    loaded.decimal_precision = blob.decimal_precision;
    loaded.max_compute_ms = blob.max_compute_ms;
    loaded.integral_tolerance_exp = blob.integral_tolerance_exp;
    loaded.ode_tolerance_exp = blob.ode_tolerance_exp;
    loaded.revision = blob.revision;

    if (!apply_snapshot(loaded)) {
        reset_defaults();
        return ESP_ERR_INVALID_ARG;
    }
    dirty_ = false;
    return ESP_OK;
}

esp_err_t SettingsStore::save_if_dirty()
{
    if (!dirty_) {
        return ESP_OK;
    }

    esp_err_t err = save_snapshot(settings_);
    if (err == ESP_OK) {
        dirty_ = false;
    }
    return err;
}

SettingsSnapshot SettingsStore::snapshot() const
{
    return settings_;
}

bool SettingsStore::dirty() const
{
    return dirty_;
}

void SettingsStore::mark_saved()
{
    dirty_ = false;
}

void SettingsStore::set_exact_mode(bool enabled)
{
    if (settings_.exact_mode == enabled) {
        return;
    }
    settings_.exact_mode = enabled;
    settings_.revision++;
    dirty_ = true;
}

void SettingsStore::toggle_exact_mode()
{
    set_exact_mode(!settings_.exact_mode);
}

void SettingsStore::set_angle_unit(AngleUnit unit)
{
    if (settings_.angle_unit == unit) {
        return;
    }
    settings_.angle_unit = unit;
    settings_.revision++;
    dirty_ = true;
}

void SettingsStore::set_decimal_precision(int32_t digits)
{
    const int32_t clamped = clamp_int(digits, 10, 200);
    if (settings_.decimal_precision == clamped) {
        return;
    }
    settings_.decimal_precision = clamped;
    settings_.revision++;
    dirty_ = true;
}

bool SettingsStore::apply_snapshot(const SettingsSnapshot &settings)
{
    if (static_cast<uint8_t>(settings.angle_unit) > static_cast<uint8_t>(AngleUnit::Grad) ||
        static_cast<uint8_t>(settings.display_format) > static_cast<uint8_t>(DisplayFormat::Engineering) ||
        static_cast<uint8_t>(settings.complex_mode) > static_cast<uint8_t>(ComplexMode::AllowComplex) ||
        settings.decimal_precision < 10 || settings.decimal_precision > 200 ||
        settings.max_compute_ms < 1000 || settings.max_compute_ms > 300000 ||
        settings.integral_tolerance_exp < -100 || settings.integral_tolerance_exp > -3 ||
        settings.ode_tolerance_exp < -100 || settings.ode_tolerance_exp > -3) {
        return false;
    }

    settings_ = settings;
    return true;
}
