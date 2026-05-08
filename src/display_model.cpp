#include "display_model.h"

#include <cstdio>
#include <cstring>
#include <string_view>

namespace {

template <size_t N>
void copy_text(char (&dest)[N], std::string_view text)
{
    const size_t len = text.size() < N - 1 ? text.size() : N - 1;
    std::memcpy(dest, text.data(), len);
    dest[len] = '\0';
}

const char *mode_name(display_mode_t mode)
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

} // namespace

extern "C" void display_model_set_boot(display_model_t *model)
{
    if (model == nullptr) {
        return;
    }

    std::memset(model, 0, sizeof(*model));
    model->status = DISPLAY_STATUS_BOOT;
    model->mode = DISPLAY_MODE_CALC;
    model->exact_mode = true;
    copy_text(model->title, "Calculator");
    copy_text(model->line1, "Starting");
    copy_text(model->line2, "BLE input ready");
    copy_text(model->line3, "Exact mode");
}

extern "C" void display_model_set_key(display_model_t *model, display_mode_t mode, bool exact_mode,
                                      const char *label, int row, int col, bool pressed)
{
    if (model == nullptr) {
        return;
    }

    model->status = DISPLAY_STATUS_EDITING;
    model->mode = mode;
    model->exact_mode = exact_mode;
    model->sequence++;
    std::snprintf(model->title, sizeof(model->title), "%s %s", mode_name(mode), exact_mode ? "EX" : "AP");
    std::snprintf(model->line1, sizeof(model->line1), "Key %s", pressed ? "down" : "up");
    std::snprintf(model->line2, sizeof(model->line2), "R%d C%d", row, col);
    std::snprintf(model->line3, sizeof(model->line3), "[%s]", label ? label : "?");
}

void display_model_set_key_text(display_model_t *model, display_mode_t mode, bool exact_mode,
                                std::string_view label, int row, int col, bool pressed)
{
    char text[24] {};
    const auto len = label.size() < sizeof(text) - 1 ? label.size() : sizeof(text) - 1;
    std::memcpy(text, label.data(), len);
    text[len] = '\0';
    display_model_set_key(model, mode, exact_mode, text, row, col, pressed);
}

extern "C" void display_model_set_release_all(display_model_t *model, display_mode_t mode, bool exact_mode)
{
    if (model == nullptr) {
        return;
    }

    model->status = DISPLAY_STATUS_READY;
    model->mode = mode;
    model->exact_mode = exact_mode;
    model->sequence++;
    std::snprintf(model->title, sizeof(model->title), "%s %s", mode_name(mode), exact_mode ? "EX" : "AP");
    copy_text(model->line1, "Ready");
    copy_text(model->line2, "All keys released");
    copy_text(model->line3, "");
}
