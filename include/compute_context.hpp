#pragma once

#include <cstdint>

#include "fixed_string.hpp"
#include "settings_store.hpp"
#include "symbol_store.hpp"

struct ComputeContext {
    uint32_t request_id = 0;
    FixedString<256> expression;
    SettingsSnapshot settings;
    SymbolSnapshot symbols;
};
