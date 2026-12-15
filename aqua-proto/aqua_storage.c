#include "aqua_transfer.h"
#include "aqua_radio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "nvs_flash.h"

static nvs_handle_t nvs;
static bool persist(const aqua_inventory_t *db, void *ctx)
{
    (void)ctx;
    esp_err_t err = nvs_set_blob(nvs, "fish_v1", db, sizeof(*db));
    if (err==ESP_OK)
        err = nvs_commit(nvs);
    if (err!=ESP_OK)
        ESP_LOGE("aquarium", "Save: %s", esp_err_to_name(err));
    return err==ESP_OK;
}

void aqua_storage_open(aqua_transfer_t *t, unsigned role)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(nvs_open("aquarium", NVS_READWRITE, &nvs));
    t->capacity = role==AQUA_TANK ? AQUA_MAX_FISH : 1;
    t->persist = persist;
    t->send = aqua_radio_send;
    size_t size = sizeof(t->db);
    esp_err_t err = nvs_get_blob(nvs, "fish_v1", &t->db, &size);
    if (err!=ESP_ERR_NVS_NOT_FOUND) {
        ESP_ERROR_CHECK(err);
        ESP_ERROR_CHECK(size==sizeof(t->db) && t->db.count<=t->capacity ? ESP_OK : ESP_ERR_INVALID_STATE);
    }
}

uint32_t aqua_ms(void)
{
    return esp_timer_get_time()/1000;
}
