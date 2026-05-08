#pragma once

#include <stdbool.h>

const char *keymap_label(int row, int col);
bool keymap_valid_position(int row, int col);
