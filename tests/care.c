#include "care.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static care_t state;
static uint32_t now=1000;

static unsigned hold(unsigned tool,bool carrying,motion_t m,int ms,gesture_t expected)
{
    unsigned hits=0;
    for (int i=0;i<ms;i+=8) {
        now+=8;
        gesture_t g=care_step(&state,&m,tool,carrying,now);
        if (g!=GESTURE_NONE) {
            assert(g==expected);
            hits++;
        }
    }
    return hits;
}

static unsigned pump(float force)
{
    motion_t m={.valid=true,.down=1};
    hold(TOOL_AIR,false,m,300,GESTURE_NONE);
    m.linear_y=-force;
    hold(TOOL_AIR,false,m,100,GESTURE_NONE);
    m.linear_y=force;
    assert(hold(TOOL_AIR,false,m,140,GESTURE_AIR)==1);
    return state.air;
}

int main(void)
{
    unsigned gentle=pump(0.25f),strong=pump(0.95f);
    assert(gentle>=6 && strong>gentle*2);
    motion_t up={.valid=true,.down=1},left=up;
    left.linear_x=1.2f;
    hold(TOOL_AIR,false,left,600,GESTURE_NONE);
    hold(TOOL_SCRUB,false,up,280,GESTURE_NONE);
    assert(!state.wiping);
    left.linear_x=0;
    left.roll=-29;
    left.pitch=-12;
    hold(TOOL_SCRUB,false,left,120,GESTURE_NONE);
    assert(state.wiping && state.x<200 && state.y<400);
    hold(TOOL_SCRUB,false,left,700,GESTURE_NONE);
    assert(!state.wiping);
    care_sweep(&state,110,now);
    hold(TOOL_SCRUB,false,(motion_t){0},420,GESTURE_NONE);
    assert(state.wiping && state.x>600);
    hold(TOOL_SCRUB,false,(motion_t){0},1100,GESTURE_NONE);
    assert(!state.wiping);

    motion_t dip={.valid=true,.pitch=-35,.roll=22,.down=0.75f,.forward=0.57f};
    motion_t tip={.valid=true,.pitch=-63,.down=0.45f,.forward=0.89f};
    hold(TOOL_FISH,false,dip,400,GESTURE_NONE);
    assert(!state.dipped);
    hold(TOOL_FISH,false,up,400,GESTURE_NONE);
    hold(TOOL_FISH,false,dip,350,GESTURE_NONE);
    assert(state.dipped && state.x>700);
    assert(hold(TOOL_FISH,false,up,280,GESTURE_SCOOP)==1);
    hold(TOOL_FISH,true,tip,900,GESTURE_NONE);
    hold(TOOL_FISH,true,up,400,GESTURE_NONE);
    hold(TOOL_FISH,true,tip,250,GESTURE_NONE);
    hold(TOOL_FISH,true,up,300,GESTURE_NONE);
    assert(hold(TOOL_FISH,true,tip,1300,GESTURE_RELEASE)==1);
    hold(TOOL_FISH,false,up,300,GESTURE_NONE);
    hold(TOOL_FISH,false,dip,210,GESTURE_NONE);
    hold(TOOL_FEED,false,up,80,GESTURE_NONE);
    hold(TOOL_FISH,false,up,300,GESTURE_NONE);
    hold(TOOL_FISH,false,dip,300,GESTURE_NONE);
    hold(TOOL_FISH,false,(motion_t){0},40,GESTURE_NONE);
    hold(TOOL_FISH,false,up,280,GESTURE_NONE);
    now=UINT32_MAX-350;
    assert(pump(0.5f)>gentle);
    printf("PASS: pump %u/%u, wipe, idle, touch sweep, dip, lift, return, mode change and sensor loss\n",gentle,strong);
    return 0;
}
