#include "esp_err.h"
#include "esp_log.h"
#include "nvs_flash.h"

#include "app_controller.h"
#include "ble_keysim.h"
#include "ssd1306.h"

static const char *TAG = "calculator";

extern "C" void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    err = ssd1306_init();
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "OLED ready on I2C addr 0x%02x", OLED_I2C_ADDR);
    } else {
        ESP_LOGW(TAG, "OLED not ready: %s", esp_err_to_name(err));
    }

    err = app_controller_init();
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "app controller ready");
    } else {
        ESP_LOGE(TAG, "app controller init failed: %s", esp_err_to_name(err));
    }

    err = ble_keysim_init();
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "BLE key simulator ready as \"%s\"", BLE_KEYSIM_DEVICE_NAME);
    } else {
        ESP_LOGE(TAG, "BLE init failed: %s", esp_err_to_name(err));
    }
}
