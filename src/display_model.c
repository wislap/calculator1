#include "display_model.h"

#include <stdio.h>
#include <string.h>

static void copy_text(char *dest, size_t dest_len, const char *text)
{
    if (dest_len == 0) {
        return;
    }
    snprintf(dest, dest_len, "%s", text ? text : "");
}

static const char *mode_name(display_mode_t mode)
{
    switch (mode) {
    case DISPLAY_MODE_CALC:
        return "Calc";
    case DISPLAY_MODE_SETTINGS:
        return "Settings";
    case DISPLAY_MODE_KEYMAP:
        return "Keymap";
    default:
        return "Unknown";
    }
}

void display_model_set_boot(display_model_t *model)
{
    if (model == NULL) {
        return;
    }

    memset(model, 0, sizeof(*model));
    model->status = DISPLAY_STATUS_BOOT;
    model->mode = DISPLAY_MODE_CALC;
    model->exact_mode = true;
    copy_text(model->title, sizeof(model->title), "Calculator");
    copy_text(model->line1, sizeof(model->line1), "Starting");
    copy_text(model->line2, sizeof(model->line2), "BLE input ready");
    copy_text(model->line3, sizeof(model->line3), "Exact mode");
}

void display_model_set_key(display_model_t *model, display_mode_t mode, bool exact_mode,
                           const char *label, int row, int col, bool pressed)
{
    if (model == NULL) {
        return;
    }

    model->status = DISPLAY_STATUS_EDITING;
    model->mode = mode;
    model->exact_mode = exact_mode;
    model->sequence++;
    snprintf(model->title, sizeof(model->title), "%s %s", mode_name(mode), exact_mode ? "EX" : "AP");
    snprintf(model->line1, sizeof(model->line1), "Key %s", pressed ? "down" : "up");
    snprintf(model->line2, sizeof(model->line2), "R%d C%d", row, col);
    snprintf(model->line3, sizeof(model->line3), "[%s]", label ? label : "?");
}

void display_model_set_release_all(display_model_t *model, display_mode_t mode, bool exact_mode)
{
    if (model == NULL) {
        return;
    }

    model->status = DISPLAY_STATUS_READY;
    model->mode = mode;
    model->exact_mode = exact_mode;
    model->sequence++;
    snprintf(model->title, sizeof(model->title), "%s %s", mode_name(mode), exact_mode ? "EX" : "AP");
    copy_text(model->line1, sizeof(model->line1), "Ready");
    copy_text(model->line2, sizeof(model->line2), "All keys released");
    copy_text(model->line3, sizeof(model->line3), "");
}
