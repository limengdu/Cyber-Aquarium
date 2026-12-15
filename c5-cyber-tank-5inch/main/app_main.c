#include "aqua_diag.h"
#include "panel_500.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include <string.h>

static tank_view_t world;
static aqua_event_t event;
static aqua_transfer_t transfer;
static aqua_diag_t diag;
static QueueHandle_t views;
static uint8_t pod[6];
static uint32_t ping_at,ping_stamp,rtt_last,pose_at,last_action;
static uint16_t pose_seq,pose_count,pose_lost;
static bool has_sequence;
static struct { uint8_t peer[6]; uint32_t stamp[3],seen; } action_history[AQUA_MAX_PEERS];

static void screen(void *unused)
{
    (void)unused;
    static tank_view_t ready;
    panel_500_start();
    uint32_t start=aqua_ms();
    for (unsigned frames=0;;++frames) {
        xQueueReceive(views,&ready,portMAX_DELAY);
        panel_500_present(&ready);
        if (!frames) ESP_LOGI("tank5","First aquarium frame sent");
        if (frames==60) ESP_LOGI("tank5","61 frames in %lu ms",(unsigned long)(aqua_ms()-start));
        vTaskDelay(1);
    }
}

static void set_pod(const uint8_t *peer)
{
    if (!memcmp(pod,peer,6))
        return;
    memcpy(pod,peer,6);
    pose_at=ping_at=rtt_last=0;
    has_sequence=false;
    pose_count=pose_lost=0;
    world.link.rtt=world.link.jitter=world.link.rate=world.link.loss=0;
}

static void process_pose(uint32_t now)
{
    if (diag.state)
        return;
    if (memcmp(pod,event.peer,6) && pose_at && now-pose_at<850)
        return;
    set_pod(event.peer);
    aqua_pose_t p;
    memcpy(&p,event.packet.bytes,sizeof(p));
    uint16_t delta=event.packet.h.seq-pose_seq;
    if (has_sequence && now-pose_at<800) {
        if (!delta || delta>32768)
            return;
        if (delta<200) pose_lost+=delta-1;
    }
    has_sequence=true;
    pose_seq=event.packet.h.seq;
    ++pose_count;
    pose_at=now;
    world.link.rssi=event.rssi;
    tank_pose(&world.scene,&p,now);
}

static bool new_action(aqua_type_t type,const aqua_action_t *action,uint32_t now)
{
    int index=type==TOSS ? 0 : type==BUBBLE ? 1 : 2;
    int slot=0;
    for (int i=0;i<AQUA_MAX_PEERS;++i) {
        if (!memcmp(action_history[i].peer,event.peer,6)) {
            slot=i;
            if (action_history[i].seen && action_history[i].stamp[index]==action->stamp)
                return false;
            break;
        }
        if (action_history[i].seen<action_history[slot].seen) slot=i;
    }
    if (memcmp(action_history[slot].peer,event.peer,6)) {
        memset(&action_history[slot],0,sizeof(action_history[slot]));
        memcpy(action_history[slot].peer,event.peer,6);
    }
    action_history[slot].seen=now;
    action_history[slot].stamp[index]=action->stamp;
    return true;
}

static void receive(uint32_t now)
{
    while (aqua_radio_next(&event)) {
        aqua_type_t type=event.packet.h.type;
        if (aqua_diag_receive(&diag,&event,false,false,now))
            continue;
        if (aqua_transfer_input(&transfer,event.peer,type,event.packet.bytes)) {
            tank_sync(&world.scene,&transfer.db);
            continue;
        }
        if (type==POSE) {
            process_pose(now);
        } else if (type==PONG && ping_at && !memcmp(pod,event.peer,6)) {
            uint32_t stamp;
            memcpy(&stamp,event.packet.bytes,sizeof(stamp));
            if (stamp==ping_stamp) {
                uint32_t rtt=event.received_us-stamp;
                if (rtt<150000) {
                    world.link.rtt=rtt;
                    if (rtt_last) world.link.jitter=(3*world.link.jitter+
                                         (rtt>rtt_last ? rtt-rtt_last : rtt_last-rtt))/4;
                    rtt_last=rtt;
                }
                ping_at=0;
            }
        } else if (!diag.state && (type==TOSS || type==BUBBLE || type==SCOOP)) {
            aqua_action_t action;
            memcpy(&action,event.packet.bytes,sizeof(action));
            if (new_action(type,&action,now)) {
                if (type==SCOOP) {
                    uint64_t uid=tank_nearest(&world.scene,aqua_clamp(action.x,0,1024));
                    bool caught=uid && aqua_start_transfer(&transfer,event.peer,uid);
                    tank_ripple(&world.scene,tank_aim(action.x),caught ? 7:2);
                } else {
                    tank_action(&world.scene,type,&action);
                }
            }
        }
    }
}

void app_main(void)
{
    vTaskPrioritySet(NULL,5);
    aqua_storage_open(&transfer,AQUA_TANK);
    aqua_radio_start(AQUA_TANK);
    aqua_radio_mac(transfer.local_mac);
    tank_seed(&transfer,transfer.local_mac);
    world.scene.oxygen=86;
    world.scene.marker=(point_t){TANK_W/2,80};
    for (int i=0;i<ALGAE;++i) world.scene.algae[i]=3+i%5;
    tank_sync(&world.scene,&transfer.db);
    world.link.channel=aqua_radio_home();
    views=xQueueCreate(1,sizeof(tank_view_t));
    ESP_ERROR_CHECK(views ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_LOGI("tank5","5-inch tank, display only, CH%u",world.link.channel);
    xQueueOverwrite(views,&world);
    ESP_ERROR_CHECK(xTaskCreate(screen,"tank_lcd",6500,NULL,3,NULL)==pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    uint32_t step=0, publish=0, report=0,graph_at=0,save_at=0;
    for (;;) {
        uint32_t now=aqua_ms();
        receive(now);
        aqua_diag_tick(&diag,now);
        world.link.live=pose_at && now-pose_at<1700;
        if (!diag.state) {
            aqua_transfer_tick(&transfer,now);
            if (world.link.live) {
                if (now-last_action>=200 && (!ping_at || now-ping_at>160)) {
                    uint32_t stamp=esp_timer_get_time();
                    if (aqua_radio_send(pod,PING,&stamp,sizeof(stamp),NULL)) {
                        last_action=ping_at=now;
                        ping_stamp=stamp;
                    }
                } else if (now-report>=210) {
                    aqua_status_t status=tank_status(&world.scene);
                    if (aqua_radio_send(pod,STATUS,&status,sizeof(status),NULL))
                        report=now;
                }
            }
            aqua_radio_discover(now);
        }
        if (now-graph_at>=1000) {
            world.link.rate=pose_count*1000/(now-graph_at);
            unsigned expected=pose_count+pose_lost;
            world.link.loss=expected ? pose_lost*100/expected : 0;
            pose_count=pose_lost=0;
            graph_at=now;
        }
        if ((int32_t)(now-step)>=0) {
            step=now+33;
            tank_step(&world.scene,&transfer.db,now);
        }
        if (world.scene.dirty && !aqua_transfer_busy(&transfer) && now-save_at>=20000) {
            world.scene.dirty=!aqua_save(&transfer);
            save_at=now;
        }
        if ((int32_t)(now-publish)>=0) {
            publish=now+33;
            xQueueOverwrite(views,&world);
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}
