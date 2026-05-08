#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

const char *keymap_label(int row, int col);
bool keymap_valid_position(int row, int col);

#ifdef __cplusplus
}
#endif
