#pragma once

#include <stdbool.h>

#include "esp_err.h"
#include "display_model.h"

#ifndef OLED_SDA_GPIO
#define OLED_SDA_GPIO 8
#endif

#ifndef OLED_SCL_GPIO
#define OLED_SCL_GPIO 9
#endif

#ifndef OLED_I2C_ADDR
#define OLED_I2C_ADDR 0x3C
#endif

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t ssd1306_init(void);
esp_err_t ssd1306_clear(void);
esp_err_t ssd1306_render_model(const display_model_t *model);

#ifdef __cplusplus
}
#endif
