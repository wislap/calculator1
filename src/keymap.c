#include "keymap.h"

#include <stdbool.h>

static const char *KEYMAP[4][12] = {
    {"SHIFT", "UP",   "MODE", "PGUP",   "7", "8", "9", "/",   "sin", "cos", "tan",  "DRG"},
    {"LEFT",  "OK",   "RIGHT","VAR",    "4", "5", "6", "*",   "log", "ln",  "sqrt", "^"},
    {"EXACT", "DOWN", "SET",  "KEYMAP", "1", "2", "3", "-",   "x2",  "inv", "n!",   "EXP"},
    {"CTRL",  "BACK", "ANS",  "PGDN",   "0", ".", "=", "+",   "(",   ")",   "pi",   "e"},
};

bool keymap_valid_position(int row, int col)
{
    return row >= 1 && row <= 4 && col >= 1 && col <= 12;
}

const char *keymap_label(int row, int col)
{
    if (!keymap_valid_position(row, col)) {
        return "?";
    }

    return KEYMAP[row - 1][col - 1];
}
