#include "pod_physics.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

__asm__(".globl _binary_reef_bin_start\n"
        "_binary_reef_bin_start:\n"
        ".incbin \"c5-feeder-pod/main/reef.bin\"\n");

static uint16_t pixels[240*296];
static canvas_t canvas={240,296,pixels};

static uint16_t screen[240*296];

static void paint(int x,int y,int w,int h,const uint16_t *data)
{
    assert(x>=0 && x+w<=240 && w>0 && y>=0 && y+h<=296 && h<=8 && h>0);
    for (int i=0;i<h;i++)
        memcpy(screen+(y+i)*240+x,data+i*w,2*w);
}

static void snapshot(const char *filename)
{
    FILE *file=fopen(filename,"wb");
    assert(file);
    size_t n=fwrite(pixels,1,sizeof(pixels),file);
    assert(n==sizeof(pixels));
    fclose(file);
}

static float ramp(float t)
{
    t=fminf(1.0f,fmaxf(0.0f,t));
    return t*t*(3-2*t);
}

static motion_t hand(uint32_t time)
{
    float t=time*0.001f;
    float left=ramp((t-2.55f)/0.62f)-ramp((t-4.68f)/0.45f);
    float right=ramp((t-5.55f)/0.6f)-ramp((t-7.85f)/0.46f);
    float angle=right*84-left*57;
    float tilt=angle*0.017453293f;
    float shake=t<0.65f || t>=2.1f ? 0:1.42f*sinf((t-0.65f)*18.85f);
    float kick=t>6.3f && t<7.8f && time%340<95 ? 1.0f:0;
    return (motion_t){.valid=true,.spin=5.2f*kick,.roll=angle,.side=sinf(tilt),.down=cosf(tilt),
        .linear_x=shake+1.18f*kick,.linear_y=0.2f*shake*shake,.impulse=sqrtf(1+shake*shake)-1};
}

int main(void)
{
    pod_view_t v={.motion.valid=true,.target=0xa2f8,.channel=149,.tank={78,62,5}};
    feed_jar_t jar;
    jar_init(&jar);
    uint32_t sample=0;
    for (int frame=0;frame<570;++frame) {
        v.now=1000+frame*1000/30;
        v.connected=v.has_status=frame>=53;
        if (frame<270) {
            while (sample<=v.now-1000) {
                v.motion=hand(sample);
                jar_step(&jar,&v.motion,sample+1000,true,v.connected,true);
                sample+=JAR_STEP_MS;
            }
            jar_snapshot(&jar,&v.jar,v.now);
            if (frame==161) v.kind=1;
        } else if (frame<352) {
            v.motion=(motion_t){.valid=true,.down=1};
            v.tool=TOOL_AIR;
            v.air=frame<325 ? 10:28;
            if (frame==290 || frame==325) v.pump_until=v.now+POD_PLAY_MS;
            if (frame==302 || frame==337) v.tank.oxygen+=5;
        } else if (frame<442) {
            v.tool=TOOL_SCRUB;
            v.aim_x=v.aim_y=512;
            v.scrubbing=frame>=365 && frame<435;
            if (v.scrubbing) {
                v.motion.roll=35*sinf((frame-365)*0.09f);
                v.motion.pitch=17*sinf((frame-365)*0.18f);
                v.aim_x=512+v.motion.roll*14;
                v.aim_y=512+v.motion.pitch*17;
                if (frame%2==0) ++v.tank.clarity;
            }
        } else {
            v.motion.roll=v.motion.pitch=0;
            v.scrubbing=false;
            v.tool=TOOL_FISH;
            v.dipped=frame>=453 && frame<466;
            if (frame==466) v.net_until=v.now+POD_PLAY_MS;
            v.transferring=frame>=466 && frame<488;
            if (frame==488) {
                v.fish=(aqua_fish_t){.uid=1,.name="EMBER KOI",.length=53,.primary=0xffbd72,.secondary=0xf35b76};
                v.fish.markings[6]=v.fish.markings[326]=200;
            }
        }
        pod_draw(&canvas,&v);
        if (!v.fish.uid) {
            pod_draw_partial(&v,!frame,paint);
            assert(memcmp(screen,pixels,sizeof(pixels))==0);
        }
        if (frame==17) snapshot("feed.raw");
        if (frame==38) snapshot("shake.raw");
        if (frame==116) snapshot("left.raw");
        if (frame==217) snapshot("toss.raw");
        if (frame==260) snapshot("stop.raw");
        if (frame==298) snapshot("air.raw");
        if (frame==400) snapshot("star.raw");
        if (frame==455) snapshot("scoop.raw");
        if (frame==507) snapshot("bowl.raw");
        if (fwrite(pixels,1,sizeof(pixels),stdout)!=sizeof(pixels)) return 1;
    }
    return 0;
}
