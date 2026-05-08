#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "esp_err.h"
#include "fixed_string.hpp"

enum class SymbolKind : uint8_t {
    BuiltinConstant,
    UserConstant,
    Variable,
};

enum class SymbolValueType : uint8_t {
    Integer,
    Rational,
    Decimal,
    Complex,
    Expression,
    Matrix,
    Vector,
    Function,
    Text,
};

struct SymbolEntry {
    FixedString<32> name;
    SymbolKind kind = SymbolKind::Variable;
    SymbolValueType value_type = SymbolValueType::Expression;
    FixedString<128> expression;
    bool persistent = true;
    bool readonly = false;
};

struct SymbolSnapshot {
    static constexpr std::size_t MAX_SYMBOLS = 32;

    std::array<SymbolEntry, MAX_SYMBOLS> entries {};
    std::size_t count = 0;
    uint32_t revision = 0;
};

class SymbolStore {
public:
    static esp_err_t save_snapshot(const SymbolSnapshot &symbols);

    void reset_defaults();
    esp_err_t load();
    esp_err_t save_if_dirty();
    [[nodiscard]] SymbolSnapshot snapshot() const;
    [[nodiscard]] const SymbolEntry *find(std::string_view name) const;
    [[nodiscard]] bool dirty() const;
    void mark_saved();

    bool set_user_symbol(std::string_view name, SymbolValueType type, std::string_view expression, bool readonly);

private:
    [[nodiscard]] bool valid_name(std::string_view name) const;
    SymbolEntry *find_mutable(std::string_view name);
    bool add(SymbolEntry entry);
    bool add_loaded_user_symbol(const SymbolEntry &entry);

    SymbolSnapshot symbols_ {};
    bool dirty_ = false;
};
