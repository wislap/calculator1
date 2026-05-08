#include "symbol_store.hpp"

#include <array>
#include <cstring>

#include "nvs.h"

namespace {

constexpr const char *NVS_NAMESPACE = "calc_app";
constexpr const char *NVS_KEY = "symbols";
constexpr uint32_t SYMBOLS_MAGIC = 0x4353594d; // CSYM
constexpr uint16_t SYMBOLS_VERSION = 1;
constexpr std::size_t MAX_PERSISTED_SYMBOLS = 22;

bool is_alpha(char ch)
{
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_';
}

bool is_alnum(char ch)
{
    return is_alpha(ch) || (ch >= '0' && ch <= '9');
}

SymbolEntry builtin(std::string_view name, SymbolValueType type, std::string_view expression)
{
    SymbolEntry entry {};
    entry.name.assign(name);
    entry.kind = SymbolKind::BuiltinConstant;
    entry.value_type = type;
    entry.expression.assign(expression);
    entry.persistent = false;
    entry.readonly = true;
    return entry;
}

struct SymbolRecord {
    char name[32];
    char expression[128];
    uint8_t kind;
    uint8_t value_type;
    uint8_t persistent;
    uint8_t readonly;
};

struct SymbolBlob {
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    uint32_t revision;
    uint32_t count;
    std::array<SymbolRecord, MAX_PERSISTED_SYMBOLS> records;
};

void copy_cstr(char *dest, std::size_t dest_len, const char *src)
{
    if (dest_len == 0) {
        return;
    }
    const std::size_t len = strnlen(src, dest_len - 1);
    std::memcpy(dest, src, len);
    dest[len] = '\0';
}

} // namespace

void SymbolStore::reset_defaults()
{
    symbols_ = SymbolSnapshot {};
    dirty_ = false;

    add(builtin("pi", SymbolValueType::Expression, "pi"));
    add(builtin("e", SymbolValueType::Expression, "e"));
    add(builtin("tau", SymbolValueType::Expression, "2*pi"));
    add(builtin("phi", SymbolValueType::Expression, "(1+sqrt(5))/2"));
    add(builtin("c", SymbolValueType::Decimal, "299792458"));
    add(builtin("G", SymbolValueType::Decimal, "6.67430e-11"));
    add(builtin("h", SymbolValueType::Decimal, "6.62607015e-34"));
    add(builtin("hbar", SymbolValueType::Expression, "h/(2*pi)"));
    add(builtin("k_B", SymbolValueType::Decimal, "1.380649e-23"));
    add(builtin("N_A", SymbolValueType::Decimal, "6.02214076e23"));

    symbols_.revision = 0;
}

esp_err_t SymbolStore::save_snapshot(const SymbolSnapshot &symbols)
{
    SymbolBlob blob {};
    blob.magic = SYMBOLS_MAGIC;
    blob.version = SYMBOLS_VERSION;
    blob.size = sizeof(SymbolBlob);
    blob.revision = symbols.revision;

    for (std::size_t i = 0; i < symbols.count && blob.count < MAX_PERSISTED_SYMBOLS; ++i) {
        const SymbolEntry &entry = symbols.entries[i];
        if (!entry.persistent || entry.kind == SymbolKind::BuiltinConstant) {
            continue;
        }
        SymbolRecord &record = blob.records[blob.count++];
        copy_cstr(record.name, sizeof(record.name), entry.name.c_str());
        copy_cstr(record.expression, sizeof(record.expression), entry.expression.c_str());
        record.kind = static_cast<uint8_t>(entry.kind);
        record.value_type = static_cast<uint8_t>(entry.value_type);
        record.persistent = entry.persistent ? 1 : 0;
        record.readonly = entry.readonly ? 1 : 0;
    }

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_blob(handle, NVS_KEY, &blob, sizeof(blob));
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err;
}

esp_err_t SymbolStore::load()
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

    SymbolBlob blob {};
    size_t len = sizeof(blob);
    err = nvs_get_blob(handle, NVS_KEY, &blob, &len);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_OK;
    }
    if (err != ESP_OK) {
        return err;
    }
    if (len != sizeof(blob) || blob.magic != SYMBOLS_MAGIC || blob.version != SYMBOLS_VERSION ||
        blob.size != sizeof(SymbolBlob) || blob.count > MAX_PERSISTED_SYMBOLS) {
        return ESP_ERR_INVALID_VERSION;
    }

    for (std::size_t i = 0; i < blob.count; ++i) {
        const SymbolRecord &record = blob.records[i];
        SymbolEntry entry {};
        entry.name.assign(record.name);
        entry.expression.assign(record.expression);
        entry.kind = record.kind == static_cast<uint8_t>(SymbolKind::UserConstant)
            ? SymbolKind::UserConstant
            : SymbolKind::Variable;
        entry.value_type = static_cast<SymbolValueType>(record.value_type);
        entry.persistent = record.persistent != 0;
        entry.readonly = record.readonly != 0;
        if (!add_loaded_user_symbol(entry)) {
            reset_defaults();
            return ESP_ERR_INVALID_ARG;
        }
    }

    symbols_.revision = blob.revision;
    dirty_ = false;
    return ESP_OK;
}

esp_err_t SymbolStore::save_if_dirty()
{
    if (!dirty_) {
        return ESP_OK;
    }

    esp_err_t err = save_snapshot(symbols_);
    if (err == ESP_OK) {
        dirty_ = false;
    }
    return err;
}

SymbolSnapshot SymbolStore::snapshot() const
{
    return symbols_;
}

const SymbolEntry *SymbolStore::find(std::string_view name) const
{
    for (std::size_t i = 0; i < symbols_.count; ++i) {
        if (symbols_.entries[i].name.equals(name)) {
            return &symbols_.entries[i];
        }
    }
    return nullptr;
}

bool SymbolStore::dirty() const
{
    return dirty_;
}

void SymbolStore::mark_saved()
{
    dirty_ = false;
}

bool SymbolStore::set_user_symbol(std::string_view name, SymbolValueType type, std::string_view expression, bool readonly)
{
    if (!valid_name(name) || expression.empty()) {
        return false;
    }

    if (SymbolEntry *existing = find_mutable(name); existing != nullptr) {
        if (existing->readonly && existing->kind == SymbolKind::BuiltinConstant) {
            return false;
        }
        existing->kind = readonly ? SymbolKind::UserConstant : SymbolKind::Variable;
        existing->value_type = type;
        existing->expression.assign(expression);
        existing->persistent = true;
        existing->readonly = readonly;
        symbols_.revision++;
        dirty_ = true;
        return true;
    }

    SymbolEntry entry {};
    entry.name.assign(name);
    entry.kind = readonly ? SymbolKind::UserConstant : SymbolKind::Variable;
    entry.value_type = type;
    entry.expression.assign(expression);
    entry.persistent = true;
    entry.readonly = readonly;
    if (!add(entry)) {
        return false;
    }
    symbols_.revision++;
    dirty_ = true;
    return true;
}

bool SymbolStore::valid_name(std::string_view name) const
{
    if (name.empty() || name.size() > FixedString<32>().capacity() || !is_alpha(name.front())) {
        return false;
    }
    for (char ch : name) {
        if (!is_alnum(ch)) {
            return false;
        }
    }
    return true;
}

SymbolEntry *SymbolStore::find_mutable(std::string_view name)
{
    for (std::size_t i = 0; i < symbols_.count; ++i) {
        if (symbols_.entries[i].name.equals(name)) {
            return &symbols_.entries[i];
        }
    }
    return nullptr;
}

bool SymbolStore::add(SymbolEntry entry)
{
    if (symbols_.count >= symbols_.entries.size()) {
        return false;
    }
    symbols_.entries[symbols_.count++] = entry;
    return true;
}

bool SymbolStore::add_loaded_user_symbol(const SymbolEntry &entry)
{
    if (!valid_name(entry.name.view()) || entry.expression.empty()) {
        return false;
    }
    if (static_cast<uint8_t>(entry.value_type) > static_cast<uint8_t>(SymbolValueType::Text)) {
        return false;
    }
    if (find(entry.name.view()) != nullptr) {
        return false;
    }
    return add(entry);
}
