#include "feed_jar.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

static feed_jar_t jar;
static uint32_t now;
static unsigned released;

static motion_t tilt(float angle)
{
    float r=angle*0.01745329252f;
    return (motion_t){.valid=true,.side=sinf(r),.down=cosf(r),.roll=angle};
}

static void advance(motion_t m,int ms,bool enabled,bool linked,bool ready)
{
    for (int t=0;t<ms;t+=5) {
        now+=5;
        unsigned sent=jar_step(&jar,&m,now,enabled,linked,ready);
        released+=sent;
        assert(sent<=3 && jar.cycle==released);
        if (sent) assert(enabled && ready);
        assert(jar.count==JAR_CAPACITY);
        jar_frame_t frame;
        jar_snapshot(&jar,&frame,now);
        assert(frame.gate>=-6 && frame.gate<=6);
        assert(frame.count==jar.count && frame.airborne<=JAR_TRAIL);
        for (unsigned i=0;i<frame.count+frame.airborne;i++) {
            grain_pose_t p=frame.grains[i];
            assert(p.tint<3);
            if (i<frame.count) {
                assert(p.x>=-60 && p.x<=60 && p.y>=76 && p.y<=180);
                assert(abs(jar.grains[i].vx)<12*GRAIN_UNIT && abs(jar.grains[i].vy)<12*GRAIN_UNIT);
            } else assert(p.y>33 && p.y<=176);
        }
    }
}

static void hold(float angle,int ms)
{
    advance(tilt(angle),ms,true,true,true);
}

static void start(void)
{
    jar_init(&jar);
    released=0;
    hold(0,500);
}

static float mean_x(void)
{
    float sum=0;
    for (unsigned i=0;i<jar.count;i++) sum+=jar.grains[i].x;
    return sum/(jar.count*GRAIN_UNIT);
}

static unsigned pulses(int side,float speed)
{
    start();
    hold(side*64,800);
    unsigned initial=released;
    motion_t kick=tilt(side*64);
    kick.spin=side*speed*5.6f;
    kick.linear_x=side*speed*1.1f;
    kick.impulse=fabsf(speed);
    for (int i=0;i<10;i++) {
        advance(kick,80,true,true,true);
        hold(side*64,220);
    }
    return released-initial;
}

int main(void)
{
    now=400;
    start();
    hold(51,950);
    assert(!released && !jar.side && mean_x()>15);
    hold(-72,95);
    hold(0,600);
    assert(!released);
    for (int s=-1;s<=1;s+=2) {
        start();
        hold(s*55,1900);
        unsigned slow=released;
        assert(slow && jar.side==s && jar.lid*s>0.5f);
        hold(s*46,600);
        assert(jar.side==s);
        unsigned stop=released;
        hold(s*40,400);
        assert(released==stop && !jar.side && fabsf(jar.lid)<0.01f);
        start();
        hold(s*74,1900);
        unsigned medium=released;
        start();
        hold(s*85,1900);
        assert(slow>=3 && medium>=2*slow && released>medium+3);
        motion_t jerk=tilt(s*85);
        jerk.impulse=0.65f;
        jerk.linear_x=-s*1.3f;
        jerk.spin=-s*4;
        unsigned paused=released;
        advance(jerk,200,true,true,true);
        assert(jar.side==s && released==paused);
        hold(s*85,12000);
        assert(released>120 && jar.count==JAR_CAPACITY && jar.side==s);
        start();
        hold(s*65,800);
        unsigned stable=released;
        motion_t sway=tilt(s*65);
        sway.linear_y=1-sway.down;
        for (int k=0;k<14;k++) {
            sway.linear_x=(k%2 ? 1.3f:-1.3f)-sway.side;
            advance(sway,110,true,true,true);
        }
        assert(released==stable);
        unsigned still=pulses(s,0),gentle=pulses(s,0.32f);
        unsigned fast=pulses(s,1),back=pulses(s,-1);
        printf("side=%d, steady=%u gentle=%u fast=%u reverse=%u\n",s,still,gentle,fast,back);
        assert(fast>gentle && gentle>still && back<=still);
    }
    start();
    motion_t front=tilt(60);
    front.forward=front.side;
    front.side=0;
    advance(front,1600,true,true,true);
    assert(released);
    start();
    front.forward=1;
    front.down=0;
    advance(front,1600,true,true,true);
    assert(!released);
    start();
    motion_t shake=tilt(0);
    shake.linear_x=1.8f;
    shake.impulse=1;
    advance(shake,95,true,true,true);
    float x=mean_x();
    hold(0,30);
    assert(x>5 && mean_x()>x);
    shake.linear_x=-1.8f;
    advance(shake,180,true,true,true);
    assert(mean_x()<0 && !released && !jar.side);
    for (int i=0;i<24;i++) {
        shake.linear_x=-shake.linear_x;
        advance(shake,115,true,true,true);
    }
    assert(!released);
    hold(0,1200);
    assert(fabsf(mean_x())<12);
    start();
    advance(tilt(79),1000,false,true,true);
    hold(79,800);
    assert(!released);
    hold(0,400);
    advance(tilt(-69),1200,true,true,false);
    assert(!released);
    advance((motion_t){0},300,true,true,true);
    assert(!jar.side && !released);
    hold(-69,1200);
    assert(!released);
    start();
    advance(tilt(0),350,true,false,true);
    advance(tilt(80),1400,true,false,true);
    assert(released && jar.count==JAR_CAPACITY);
    hold(80,1000);
    assert(jar.count==40 && !jar.side);
    start();
    motion_t touch={0};
    jar_tap(&jar,&touch,now);
    advance(touch,1900,true,true,true);
    assert(released==3 && jar.count==JAR_CAPACITY && !jar.side);
    now=UINT32_MAX-1200;
    start();
    hold(-71,1600);
    assert(released>4 && released<14);
    puts("PASS: direction, rate, unlimited supply, tilt hysteresis, inertia, recovery, offline, touch, wrap");
}
