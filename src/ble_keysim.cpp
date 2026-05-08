#include "ble_keysim.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "esp_bt.h"
#include "esp_log.h"
#include "esp_nimble_hci.h"
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "host/util/util.h"
#include "key_event.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

namespace {

constexpr const char *TAG = "ble_keysim";
constexpr uint8_t PROTOCOL_MAGIC = 0xCA;
constexpr uint8_t PROTOCOL_VERSION = 0x01;
constexpr size_t KEY_PACKET_SIZE = 8;

uint8_t own_addr_type;
int last_seq = -1;

const ble_uuid128_t service_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x40, 0x6e);

const ble_uuid128_t event_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x02, 0x00, 0x40, 0x6e);

int gap_event(struct ble_gap_event *event, void *arg);
int event_access(uint16_t conn_handle, uint16_t attr_handle,
                 struct ble_gatt_access_ctxt *ctxt, void *arg);

uint16_t crc16_ccitt(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xffff;

    for (size_t i = 0; i < len; ++i) {
        crc ^= static_cast<uint16_t>(data[i]) << 8;
        for (int bit = 0; bit < 8; ++bit) {
            if ((crc & 0x8000) != 0) {
                crc = (crc << 1) ^ 0x1021;
            } else {
                crc <<= 1;
            }
        }
    }

    return crc;
}

ble_gatt_chr_def characteristics[] = {
    {
        &event_uuid.u,
        event_access,
        nullptr,
        nullptr,
        BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
        0,
        nullptr,
        nullptr,
    },
    {},
};

const ble_gatt_svc_def services[] = {
    {
        BLE_GATT_SVC_TYPE_PRIMARY,
        &service_uuid.u,
        nullptr,
        characteristics,
    },
    {},
};

void advertise()
{
    ble_hs_adv_fields fields {};
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.uuids128 = &service_uuid;
    fields.num_uuids128 = 1;
    fields.uuids128_is_complete = 1;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "set advertising fields failed: rc=%d", rc);
        return;
    }

    ble_hs_adv_fields rsp_fields {};
    rsp_fields.name = reinterpret_cast<const uint8_t *>(BLE_KEYSIM_DEVICE_NAME);
    rsp_fields.name_len = std::strlen(BLE_KEYSIM_DEVICE_NAME);
    rsp_fields.name_is_complete = 1;

    rc = ble_gap_adv_rsp_set_fields(&rsp_fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "set scan response fields failed: rc=%d", rc);
        return;
    }

    ble_gap_adv_params params {};
    params.conn_mode = BLE_GAP_CONN_MODE_UND;
    params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    rc = ble_gap_adv_start(own_addr_type, nullptr, BLE_HS_FOREVER, &params, gap_event, nullptr);
    if (rc != 0) {
        ESP_LOGE(TAG, "start advertising failed: rc=%d", rc);
    } else {
        ESP_LOGI(TAG, "advertising as \"%s\"", BLE_KEYSIM_DEVICE_NAME);
    }
}

int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            last_seq = -1;
            ESP_LOGI(TAG, "BLE connected");
        } else {
            ESP_LOGW(TAG, "BLE connect failed: status=%d", event->connect.status);
            advertise();
        }
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "BLE disconnected");
        key_event_release_all();
        last_seq = -1;
        advertise();
        return 0;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        return 0;
    default:
        return 0;
    }
}

int event_access(uint16_t conn_handle, uint16_t attr_handle,
                 struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) {
        return BLE_ATT_ERR_UNLIKELY;
    }

    std::array<uint8_t, KEY_PACKET_SIZE> data {};
    uint16_t len = 0;
    int rc = ble_hs_mbuf_to_flat(ctxt->om, data.data(), data.size(), &len);
    if (rc != 0) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    if (len != data.size()) {
        ESP_LOGW(TAG, "invalid key packet length: len=%u expected=%u", len, static_cast<unsigned>(data.size()));
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    if (data[0] != PROTOCOL_MAGIC || data[1] != PROTOCOL_VERSION) {
        ESP_LOGW(TAG, "invalid key packet header: magic=0x%02x version=%u", data[0], data[1]);
        return BLE_ATT_ERR_VALUE_NOT_ALLOWED;
    }

    uint16_t received_crc = static_cast<uint16_t>(data[6]) | (static_cast<uint16_t>(data[7]) << 8);
    uint16_t expected_crc = crc16_ccitt(data.data(), 6);
    if (received_crc != expected_crc) {
        ESP_LOGW(TAG, "invalid key packet crc: received=0x%04x expected=0x%04x", received_crc, expected_crc);
        return BLE_ATT_ERR_VALUE_NOT_ALLOWED;
    }

    uint8_t seq = data[2];
    if (last_seq == seq) {
        ESP_LOGD(TAG, "duplicate key packet seq=%u", seq);
        return 0;
    }

    esp_err_t err = key_event_handle(static_cast<key_event_type_t>(data[3]), data[4], data[5]);
    if (err != ESP_OK) {
        return BLE_ATT_ERR_VALUE_NOT_ALLOWED;
    }

    last_seq = seq;
    return 0;
}

void on_reset(int reason)
{
    ESP_LOGE(TAG, "BLE reset: reason=%d", reason);
}

void on_sync()
{
    int rc = ble_hs_util_ensure_addr(0);
    assert(rc == 0);

    rc = ble_hs_id_infer_auto(0, &own_addr_type);
    assert(rc == 0);

    advertise();
}

void host_task(void *param)
{
    (void)param;
    ESP_LOGI(TAG, "BLE host task started");
    nimble_port_run();
    nimble_port_freertos_deinit();
}

} // namespace

extern "C" esp_err_t ble_keysim_init(void)
{
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT));

    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        return err;
    }

    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.sync_cb = on_sync;

    ble_svc_gap_init();
    ble_svc_gatt_init();

    int rc = ble_gatts_count_cfg(services);
    if (rc != 0) {
        return ESP_FAIL;
    }
    rc = ble_gatts_add_svcs(services);
    if (rc != 0) {
        return ESP_FAIL;
    }

    rc = ble_svc_gap_device_name_set(BLE_KEYSIM_DEVICE_NAME);
    if (rc != 0) {
        return ESP_FAIL;
    }

    nimble_port_freertos_init(host_task);
    return ESP_OK;
}
