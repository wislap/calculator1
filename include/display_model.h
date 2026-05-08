#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DISPLAY_STATUS_BOOT = 1,
    DISPLAY_STATUS_READY = 2,
    DISPLAY_STATUS_EDITING = 3,
    DISPLAY_STATUS_COMPUTING = 4,
    DISPLAY_STATUS_ERROR = 5,
} display_status_t;

typedef enum {
    DISPLAY_MODE_CALC = 1,
    DISPLAY_MODE_SETTINGS = 2,
    DISPLAY_MODE_KEYMAP = 3,
} display_mode_t;

typedef struct {
    display_status_t status;
    display_mode_t mode;
    bool exact_mode;
    uint32_t sequence;
    char title[24];
    char line1[24];
    char line2[24];
    char line3[24];
} display_model_t;

void display_model_set_boot(display_model_t *model);
void display_model_set_key(display_model_t *model, display_mode_t mode, bool exact_mode,
                           const char *label, int row, int col, bool pressed);
void display_model_set_release_all(display_model_t *model, display_mode_t mode, bool exact_mode);

#ifdef __cplusplus
}

#include <string_view>

void display_model_set_key_text(display_model_t *model, display_mode_t mode, bool exact_mode,
                                std::string_view label, int row, int col, bool pressed);
#endif
