#include "aqua_diag.h"
#include "care.h"
#include "aqua_panel.h"
#include "aqua_transfer.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "panel_201.h"
#include "pod_physics.h"
#include <stdlib.h>
#include <string.h>

typedef struct { point_t start,end; uint32_t duration; } touch_t;
typedef struct { touch_t tap; uint32_t start,last; bool down,sent; } finger_t;
static QueueHandle_t touches,views;
static aqua_transfer_t transfer;
static aqua_diag_t diag;
static aqua_event_t event;
static pod_view_t view;
static feed_jar_t jar;
static care_t care;
static uint8_t target[6];
static uint32_t action_seq,last_status;
static struct { aqua_action_t action; aqua_type_t type; unsigned repeats; uint32_t next; } action;

static bool horizontal(const touch_t *tap)
{
    int dx=abs(tap->end.x-tap->start.x),dy=abs(tap->end.y-tap->start.y);
    return tap->start.y>=32 && tap->start.y<POD_BAR_Y && dx>=42 && dx>dy*3/2;
}

static bool track(finger_t *f,bool pressed,point_t p,uint32_t now)
{
    if (pressed) {
        if (!f->down)
            *f=(finger_t){.tap.start=p,.start=now,.down=true};
        f->last=now;
        if (f->sent) return false;
        f->tap.end=p;
        if (f->tap.start.y<POD_BAR_Y && !horizontal(&f->tap)) return false;
    } else {
        if (!f->down || now-f->last<18) return false;
        f->down=false;
        if (f->sent) return false;
    }
    f->sent=true;
    f->tap.duration=f->last-f->start;
    return true;
}

static void read_touch(void *unused)
{
    (void)unused;
    finger_t finger={0};
    uint32_t start=aqua_ms(),samples=0;
    for (;;) {
        point_t p={0};
        bool pressed=panel_201_touch(&p);
        uint32_t now=aqua_ms();
        if (track(&finger,pressed,p,now))
            xQueueSend(touches,&finger.tap,0);
        if (samples<300 && ++samples==300)
            ESP_LOGI("pod_touch","300 polls in %lu ms",(unsigned long)(now-start));
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

static uint32_t patch_us;

static void flush_patch(int x,int y,int w,int h,const uint16_t *pixels)
{
    int64_t start=esp_timer_get_time();
    panel_patch(x,y,w,h,pixels);
    patch_us+=esp_timer_get_time()-start;
}

static void screen(void *bus)
{
    panel_201_start(bus);
    ESP_ERROR_CHECK(xTaskCreate(read_touch,"pod_touch",3072,NULL,4,NULL)==pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    static pod_view_t state;
    bool was_partial=false;
    uint32_t first_frame=0,frames=0,draw_us=0,present_us=0;
    for (;;) {
        if (xQueueReceive(views,&state,portMAX_DELAY)==pdTRUE) {
            int64_t start=esp_timer_get_time();
            bool partial=state.calibration==CAL_IDLE && !state.testing &&
                         !(state.tool==TOOL_FISH && state.fish.uid);
            if (partial) {
                patch_us=0;
                pod_draw_partial(&state,!was_partial,flush_patch);
            } else {
                pod_draw(panel_canvas(),&state);
                int64_t before=esp_timer_get_time();
                panel_present();
                patch_us=esp_timer_get_time()-before;
            }
            was_partial=partial;
            if (frames<=60) {
                if (frames) {
                    draw_us+=esp_timer_get_time()-start-patch_us;
                    present_us+=patch_us;
                }
                if (!frames) {
                    first_frame=aqua_ms();
                    ESP_LOGI("pod_lcd","First frame sent, input: %s",state.motion.valid ? "motion" : "touch");
                } else if (frames==60) {
                    ESP_LOGI("pod_lcd","60 frame updates in %lu ms",(unsigned long)(aqua_ms()-first_frame));
                    ESP_LOGI("pod_lcd","Mean draw %lu us, present %lu us",
                             (unsigned long)(draw_us/frames),(unsigned long)(present_us/frames));
                }
                ++frames;
            }
        }
        vTaskDelay(1);
    }
}

static void queue_action(aqua_type_t type,unsigned count,uint16_t x,uint16_t mg)
{
    if (action.repeats && type!=SCOOP)
        return;
    action.action=(aqua_action_t){.stamp=++action_seq,.x=x,.mg=mg,.amount=count,.kind=view.kind};
    action.type=type;
    action.repeats=type==SCOOP ? 8 : 3;
    action.next=aqua_ms();
}

static void activate(gesture_t which,uint32_t now)
{
    if (diag.state || which==GESTURE_NONE)
        return;
    if (which==GESTURE_FEED) {
        jar_tap(&jar,&view.motion,now);
        return;
    }
    if (which==GESTURE_AIR) {
        view.pump_until=now+POD_PLAY_MS;
        view.air=care.air ? care.air:15;
    }
    if (which==GESTURE_SCOOP) {
        if (transfer.db.count || aqua_transfer_busy(&transfer) || action.repeats) return;
        view.net_until=now+POD_PLAY_MS;
    }
    if (!view.connected) return;
    uint16_t x=care.tool==TOOL_FISH ? care.x:512;
    uint16_t mg=aqua_clamp(view.motion.impulse*1000,0,4000);
    switch (which) {
    case GESTURE_AIR: queue_action(BUBBLE,view.air,512,mg);break;
    case GESTURE_SCOOP:
        transfer.rejected=false;
        queue_action(SCOOP,0,x,mg);
        break;
    case GESTURE_RELEASE:
        if (transfer.db.count)
            aqua_start_transfer(&transfer,target,transfer.db.fish[0].uid);
        break;
    default: break;
    }
}

static void touch_input(const touch_t *tap,uint32_t now)
{
    int x=tap->end.x,y=tap->end.y,dx=x-tap->start.x;
    if (imu_calibrating() || diag.state) return;
    if (horizontal(tap)) {
        view.tool=(view.tool+(dx<0 ? 1 : TOOL_COUNT-1))%TOOL_COUNT;
        care_reset(&care);
        view.scrubbing=view.dipped=false;
    } else if (tap->start.y>=POD_BAR_Y) {
        view.tool=aqua_clamp((tap->start.x-POD_TAB_X)/POD_TAB_W,0,TOOL_COUNT-1);
        care_reset(&care);
        view.scrubbing=view.dipped=false;
    } else if (abs(dx)>22 || abs(y-tap->start.y)>22 || y>=POD_BAR_Y) {
        return;
    } else if (y<36 && x>=134 && view.motion.valid && !diag.state) {
        imu_calibrate(now);
        care_reset(&care);
        view.scrubbing=view.dipped=false;
    } else if (y<32 && x<134 && !diag.state && !aqua_transfer_busy(&transfer)) {
        if (aqua_radio_target(target,true,now)) {
            care_reset(&care);
            action.repeats=0;
            jar_cancel(&jar);
            view.tank=(aqua_status_t){0};
            last_status=0;
        }
    } else if (view.tool==TOOL_FEED && y>=202 && x>=POD_SWATCH_X) {
        view.kind=aqua_clamp((x-POD_SWATCH_X)/POD_SWATCH_W,0,2);
    } else if (y>=32 && y<POD_BAR_Y) {
        switch (view.tool) {
        case TOOL_FEED: if (tap->duration<550) activate(GESTURE_FEED,now);break;
        case TOOL_AIR: care_reset(&care);activate(GESTURE_AIR,now);break;
        case TOOL_SCRUB: care_sweep(&care,y,now);break;
        case TOOL_FISH: care_reset(&care);activate(transfer.db.count ? GESTURE_RELEASE : GESTURE_SCOOP,now);break;
        }
    }
}

void app_main(void)
{
    vTaskPrioritySet(NULL,5);
    i2c_master_bus_handle_t bus=panel_201_bus();
    aqua_storage_open(&transfer,AQUA_POD);
    imu_open();
    aqua_radio_start(AQUA_POD);
    action_seq=esp_random();
    jar_init(&jar);
    view.channel=aqua_radio_home();
    touches=xQueueCreate(6,sizeof(touch_t));
    views=xQueueCreate(1,sizeof(pod_view_t));
    ESP_ERROR_CHECK(touches && views ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(screen,"pod_lcd",5000,bus,3,NULL)==pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    uint32_t next_imu=0,next_view=0;
    int64_t next_pose=0;
    for (;;) {
        uint32_t now=aqua_ms();
        if (!diag.state) {
            bool online=view.connected;
            uint8_t old[6];
            memcpy(old,target,6);
            view.connected=aqua_radio_target(target,false,now);
            if (online!=view.connected || memcmp(old,target,6)) {
                view.net_until=0;
                care_reset(&care);
                action.repeats=0;
                jar_cancel(&jar);
                last_status=0;
                view.tank=(aqua_status_t){0};
            }
        }
        while (aqua_radio_next(&event)) {
            aqua_type_t type=event.packet.h.type;
            bool selected=memcmp(event.peer,target,6)==0;
            if (aqua_diag_receive(&diag,&event,true,selected && !aqua_transfer_busy(&transfer),now))
                continue;
            if (type>=FISH_OFFER && type<=FISH_BUSY &&
                (type!=FISH_OFFER || selected || !memcmp(event.peer,transfer.db.incoming.mac,6))) {
                aqua_transfer_input(&transfer,event.peer,type,event.packet.bytes);
            } else if (selected && type==PING) {
                aqua_radio_send(target,PONG,event.packet.bytes,sizeof(uint32_t),NULL);
            } else if (selected && type==STATUS) {
                memcpy(&view.tank,event.packet.bytes,sizeof(view.tank));
                last_status=now;
            }
        }
        aqua_diag_tick(&diag,now);
        if (last_status && now-last_status>2200) view.tank=(aqua_status_t){0};
        touch_t tap;
        while (xQueueReceive(touches,&tap,0)==pdTRUE) {
            touch_input(&tap,now);
            static const char *const names[]={"Feed","Air","Clean","Fish"};
            ESP_LOGI("pod_touch","(%d,%d) to (%d,%d) %lu ms: %s",tap.start.x,tap.start.y,
                     tap.end.x,tap.end.y,(unsigned long)tap.duration,names[view.tool]);
            next_view=now;
        }
        if ((int32_t)(now-next_imu)>=0) {
            // Keep sensing and grain integration on the same clock, even with scheduler jitter.
            uint32_t period=JAR_STEP_MS;
            next_imu=now-next_imu>=period ? now+period:next_imu+period;
            int64_t start=esp_timer_get_time();
            imu_sample(&view.motion,now);
            int64_t sampled=esp_timer_get_time();
            if (diag.state || imu_calibrating() || aqua_transfer_busy(&transfer)) {
                care_reset(&care);
            } else {
                gesture_t gesture=care_step(&care,&view.motion,view.tool,transfer.db.count!=0,now);
                activate(gesture,now);
            }
            view.scrubbing=care.wiping;
            view.dipped=care.dipped;
            view.aim_x=care.x;
            view.aim_y=care.y;
            bool feeding=view.tool==TOOL_FEED && !diag.state && !imu_calibrating() &&
                         !aqua_transfer_busy(&transfer);
            unsigned grains=jar_step(&jar,&view.motion,now,feeding,view.connected,!action.repeats);
            if (grains && view.connected)
                queue_action(TOSS,grains,512,aqua_clamp(view.motion.impulse*1000,0,4000));
            static uint32_t samples,imu_us,jar_us;
            if (samples<250) {
                imu_us+=sampled-start;
                jar_us+=esp_timer_get_time()-sampled;
                if (++samples==250)
                    ESP_LOGI("pod_feed","Mean IMU %lu us, jar %lu us",
                             (unsigned long)(imu_us/samples),(unsigned long)(jar_us/samples));
            }
        }
        if (!diag.state) {
            aqua_transfer_tick(&transfer,now);
            if (action.type==SCOOP && (aqua_transfer_busy(&transfer) || transfer.db.count))
                action.repeats=0;
            if (view.connected && action.repeats && (int32_t)(now-action.next)>=0 &&
                aqua_radio_send(target,action.type,&action.action,sizeof(action.action),NULL)) {
                --action.repeats;
                action.next=now+(action.type==SCOOP ? 115 : 25);
            }
            int64_t us=esp_timer_get_time();
            if (us>=next_pose) {
                next_pose=us-next_pose>17000 ? us+16667 : next_pose+16667;
                aqua_pose_t pose={
                    .tool=view.tool,.kind=view.kind,.pitch10=view.motion.pitch*10,.roll10=view.motion.roll*10,
                    .x=view.tool==TOOL_SCRUB || view.tool==TOOL_FISH ? care.x:512,
                    .y=view.tool==TOOL_SCRUB ? care.y:512,
                    .mg=aqua_clamp(view.motion.impulse*1000,0,4000),
                    .active=view.tool==TOOL_FEED ? jar.side!=0 : view.tool==TOOL_SCRUB ? view.scrubbing :
                            view.tool==TOOL_FISH ? view.dipped : (int32_t)(view.pump_until-now)>0,
                };
                if (view.connected && !imu_calibrating()) aqua_radio_send(target,POSE,&pose,sizeof(pose),NULL);
            }
            aqua_radio_discover(now);
        }
        if ((int32_t)(now-next_view)>=0) {
            next_view=now+33;
            view.now=now;
            jar_snapshot(&jar,&view.jar,now);
            view.calibration=imu_calibration(now);
            view.target=(target[4]<<8)|target[5];
            view.has_status=view.connected && last_status && now-last_status<=2200;
            view.transferring=aqua_transfer_busy(&transfer)||(action.type==SCOOP && action.repeats);
            view.testing=diag.state!=0;
            view.rejected=transfer.rejected;
            if (transfer.db.count) view.fish=transfer.db.fish[0];
            else view.fish.uid=0;
            xQueueOverwrite(views,&view);
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}
