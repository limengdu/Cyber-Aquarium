#include "aqua_radio.h"
#include "aqua_pair.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "sdkconfig.h"
#include <stdatomic.h>
#include <string.h>

static const uint8_t broadcast[6] = {255,255,255,255,255,255};
static QueueHandle_t inbox;
static atomic_bool sending;
static uint32_t sent_at, beacon_at;
static uint16_t seq, pose_seq;
static unsigned role;
static uint8_t channel;
static bool test_rate;
static struct {
    uint8_t mac[6];
    int8_t rssi;
    uint32_t seen;
} nearby[AQUA_MAX_PEERS];

static void receive(const esp_now_recv_info_t *info, const uint8_t *bytes, int len)
{
    static aqua_event_t event;
    if (len<0 || !aqua_unpack(&event.packet, bytes, len))
        return;
    bool is_broadcast = !memcmp(info->des_addr, broadcast, 6);
    if (is_broadcast!=(event.packet.h.type==BEACON))
        return;
    memcpy(event.peer, info->src_addr, 6);
    event.rssi = info->rx_ctrl ? info->rx_ctrl->rssi : -127;
    event.received_us = (uint32_t)esp_timer_get_time();
    xQueueSend(inbox, &event, 0);
}

static void sent(const esp_now_send_info_t *info, esp_now_send_status_t status)
{
    (void)info;
    (void)status;
    atomic_store(&sending, false);
}

static void rate(const uint8_t *mac)
{
    esp_now_rate_config_t config = {
        .phymode=channel<=14 ? WIFI_PHY_MODE_11G : WIFI_PHY_MODE_11A,
        .rate=test_rate || !memcmp(mac,broadcast,6) ? WIFI_PHY_RATE_6M : WIFI_PHY_RATE_24M,
    };
    esp_err_t err = esp_now_set_peer_rate_config(mac, &config);
    if (err!=ESP_OK)
        ESP_LOGW("aqua_radio", "Set peer rate: %s", esp_err_to_name(err));
}

static bool add_peer(const uint8_t *mac)
{
    if (esp_now_is_peer_exist(mac))
        return true;
    esp_now_peer_info_t peer = {.ifidx=WIFI_IF_STA,.encrypt=memcmp(mac,broadcast,6)!=0};
    memcpy(peer.peer_addr, mac, 6);
    if (peer.encrypt)
        memcpy(peer.lmk, aqua_lmk, sizeof(peer.lmk));
    if (esp_now_add_peer(&peer)!=ESP_OK)
        return false;
    rate(mac);
    return true;
}

uint8_t aqua_radio_home(void)
{
    return CONFIG_AQUA_CHANNEL;
}

bool aqua_radio_channel(uint8_t target, bool benchmark)
{
    if (esp_wifi_set_channel(target, WIFI_SECOND_CHAN_NONE)!=ESP_OK)
        return false;
    channel = target;
    test_rate = benchmark;
    esp_now_peer_info_t peer;
    bool first = true;
    while (esp_now_fetch_peer(first, &peer)==ESP_OK) {
        rate(peer.peer_addr);
        first = false;
    }
    if (esp_now_is_peer_exist(broadcast))
        rate(broadcast);
    return true;
}

void aqua_radio_mac(uint8_t mac[6])
{
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, mac));
}

void aqua_radio_start(unsigned device_role)
{
    role = device_role;
    inbox = xQueueCreate(12, sizeof(aqua_event_t));
    ESP_ERROR_CHECK(inbox ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    config.nvs_enable = 0;
    ESP_ERROR_CHECK(esp_wifi_init(&config));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_country_code(CONFIG_AQUA_COUNTRY, false));
    ESP_ERROR_CHECK(esp_wifi_set_band_mode(WIFI_BAND_MODE_AUTO));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_set_pmk(aqua_pmk));
    ESP_ERROR_CHECK(aqua_radio_channel(aqua_radio_home(), false) ? ESP_OK : ESP_FAIL);
    ESP_ERROR_CHECK(add_peer(broadcast) ? ESP_OK : ESP_FAIL);
    ESP_ERROR_CHECK(esp_now_register_send_cb(sent));
    ESP_ERROR_CHECK(esp_now_register_recv_cb(receive));
    ESP_LOGI("aqua_radio", "5GHz ESP-NOW, CH%u", channel);
}

bool aqua_radio_send(const uint8_t *peer, aqua_type_t type, const void *data, size_t size, void *ctx)
{
    (void)ctx;
    uint32_t now = aqua_ms();
    if ((atomic_load(&sending) && now-sent_at<80) || !add_peer(peer))
        return false;
    static aqua_packet_t packet;
    size_t len = aqua_pack(&packet, type, type==POSE ? pose_seq : seq++, now, data, size);
    if (!len)
        return false;
    sent_at = now;
    atomic_store(&sending, true);
    if (esp_now_send(peer, (const uint8_t *)&packet, len)!=ESP_OK) {
        atomic_store(&sending, false);
        return false;
    }
    if (type==POSE)
        ++pose_seq;
    return true;
}

static void found(const aqua_event_t *event)
{
    aqua_beacon_t info;
    memcpy(&info, event->packet.bytes, sizeof(info));
    if (info.group!=AQUA_GROUP || info.channel!=aqua_radio_home() ||
        info.role!=(role==AQUA_POD ? AQUA_TANK : AQUA_POD))
        return;
    uint32_t now = aqua_ms();
    int slot = -1;
    for (int i=0; i<AQUA_MAX_PEERS; ++i) {
        if (nearby[i].seen && !memcmp(event->peer, nearby[i].mac, 6)) {
            slot = i;
            break;
        }
        if (slot<0 && (!nearby[i].seen || now-nearby[i].seen>15000))
            slot = i;
    }
    if (slot<0)
        return;
    if (nearby[slot].seen && memcmp(nearby[slot].mac, event->peer, 6))
        esp_now_del_peer(nearby[slot].mac);
    if (add_peer(event->peer)) {
        memcpy(nearby[slot].mac, event->peer, 6);
        nearby[slot].rssi = event->rssi;
        nearby[slot].seen = now;
    }
}

bool aqua_radio_next(aqua_event_t *event)
{
    while (xQueueReceive(inbox, event, 0)==pdTRUE) {
        if (event->packet.h.type==BEACON)
            found(event);
        else if (esp_now_is_peer_exist(event->peer))
            return true;
    }
    return false;
}

void aqua_radio_discover(uint32_t now)
{
    if (channel!=aqua_radio_home() || test_rate || now-beacon_at<500)
        return;
    aqua_beacon_t beacon = {AQUA_GROUP,role,channel};
    if (aqua_radio_send(broadcast,BEACON,&beacon,sizeof(beacon),NULL))
        beacon_at = now;
}

bool aqua_radio_target(uint8_t target[6], bool next, uint32_t now)
{
    int current=-1, strongest=-1;
    for (int i=0; i<AQUA_MAX_PEERS; ++i) {
        if (!nearby[i].seen || now-nearby[i].seen>2500)
            continue;
        if (!memcmp(target,nearby[i].mac,6))
            current = i;
        if (strongest<0 || nearby[i].rssi>nearby[strongest].rssi)
            strongest = i;
    }
    if (next && current>=0) {
        for (int n=1; n<AQUA_MAX_PEERS; ++n) {
            int i = (current+n)%AQUA_MAX_PEERS;
            if (nearby[i].seen && now-nearby[i].seen<=2500) {
                current = i;
                break;
            }
        }
    }
    int selected = current>=0 ? current : strongest;
    if (selected<0)
        return false;
    memcpy(target,nearby[selected].mac,6);
    return true;
}
