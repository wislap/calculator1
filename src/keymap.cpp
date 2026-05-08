#include "keymap.h"

#include <array>
#include <cstddef>

namespace {

using KeyRow = std::array<const char *, 12>;

constexpr std::array<KeyRow, 4> KEYMAP {{
    {{"SHIFT", "UP",   "MODE", "PGUP",   "7", "8", "9", "/",   "sin", "cos", "tan",  "DRG"}},
    {{"LEFT",  "OK",   "RIGHT","VAR",    "4", "5", "6", "*",   "log", "ln",  "sqrt", "^"}},
    {{"EXACT", "DOWN", "SET",  "KEYMAP", "1", "2", "3", "-",   "x2",  "inv", "n!",   "EXP"}},
    {{"CTRL",  "BACK", "ANS",  "PGDN",   "0", ".", "=", "+",   "(",   ")",   "pi",   "e"}},
}};

} // namespace

extern "C" bool keymap_valid_position(int row, int col)
{
    return row >= 1 && row <= static_cast<int>(KEYMAP.size()) &&
           col >= 1 && col <= static_cast<int>(KEYMAP.front().size());
}

extern "C" const char *keymap_label(int row, int col)
{
    if (!keymap_valid_position(row, col)) {
        return "?";
    }

    return KEYMAP[static_cast<size_t>(row - 1)][static_cast<size_t>(col - 1)];
}
