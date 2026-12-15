#include "feed_jar.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { OPEN_MS=140, ARM_MS=160, U=GRAIN_UNIT, DIAMETER=2714 };
static const float dt=JAR_STEP_MS*0.001f;

static float limit(float n,float lo,float hi)
{
    return fminf(hi,fmaxf(lo,n));
}

static bool pending(uint32_t until,uint32_t now)
{
    return until && (int32_t)(until-now)>0;
}

void jar_init(feed_jar_t *j)
{
    *j=(feed_jar_t){.count=JAR_CAPACITY,.gy=1};
    for (unsigned i=0;i<j->count;i++) {
        int row=i/9,col=i%9;
        j->grains[i]=(grain_t){.x=U*((col-4)*10.8f+(row%2 ? 3:-2)),
            .y=U*(169-row*10.5f-0.4f*(col%3)),.tint=(i*7%5)%3};
    }
}

void jar_cancel(feed_jar_t *j)
{
    j->side=j->candidate=0;
    j->tilted=j->settled=j->manual=j->manual_until=0;
    j->armed=false;
    j->boost=0;
    j->brake_until=0;
}

void jar_tap(feed_jar_t *j,const motion_t *m,uint32_t now)
{
    if (!j->count || j->side || pending(j->happy_until,now)) return;
    j->manual=3;
    j->manual_until=now+1500;
    j->side=m->valid && m->side<0 ? -1:1;
    j->released_at=0;
}

static void gate(feed_jar_t *j,const motion_t *m,uint32_t now)
{
    if (j->manual) {
        if (!pending(j->manual_until,now)) jar_cancel(j);
        return;
    }
    if (!m->valid || !j->count || (fabsf(m->forward)>0.975f && fabsf(m->side)<0.18f)) {
        jar_cancel(j);
        return;
    }
    // Use gravity for the latch. Short translations affect loose grains only.
    float front=fmaxf(0,m->forward);
    float tilt=sqrtf(m->side*m->side+front*front);
    if (m->down>0.87f) {
        if (!j->settled) j->settled=now;
        if (now-j->settled>=ARM_MS) j->armed=true;
    } else j->settled=0;
    if (j->side) {
        if (m->down>0.74f || (j->side*m->side< -0.27f && m->down> -0.5f) ||
            (m->down>=0 && tilt<0.62f)) {
            j->side=0;
            j->tilted=0;
            j->boost=0;
            j->brake_until=0;
        }
        return;
    }
    int dir=m->side< -0.12f ? -1:1;
    if (!j->armed || m->down>0.616f || (tilt<0.77f && m->down>=0)) {
        j->tilted=0;
        return;
    }
    if (!j->tilted || dir!=j->candidate) {
        j->candidate=dir;
        j->tilted=now;
    }
    if (now-j->tilted>=OPEN_MS) {
        j->side=dir;
        j->released_at=0;
        j->tilted=0;
    }
}

static inline int bound(int x,int lo,int hi)
{
    return x<lo ? lo:x>hi ? hi:x;
}

static inline void bounce(grain_t *p,int nx,int ny,int depth)
{
    if (depth<=0) return;
    p->x+=nx*depth/U;
    p->y+=ny*depth/U;
    int v=(p->vx*nx+p->vy*ny)/U;
    if (v>=0) return;
    int tangent=(p->vy*nx-p->vx*ny)/U;
    int friction=bound(tangent,v*44/U,-v*44/U);
    int impulse=-v*(v< -113 ? 364:261)/U;
    p->vx+=(nx*impulse+ny*friction)/U;
    p->vy+=(ny*impulse-nx*friction)/U;
}

// Inward normals of the shoulder, side wall, heel and rounded base, inset by a grain radius.
static void walls(grain_t *p)
{
    int sign=p->x<0 ? -1:1;
    bounce(p,0,U,76*U-p->y);
    if (p->y<106*U) {
        bounce(p,-sign*160,200,((abs(p->x)-35*U)*160+(76*U-p->y)*200)/U);
        bounce(p,-sign*238,95,((abs(p->x)-59*U)*238+(101*U-p->y)*95)/U);
    }
    bounce(p,-sign*U,0,abs(p->x)-60*U);
    if (p->y>142*U) {
        bounce(p,-sign*243,-81,((abs(p->x)-60*U)*243+(p->y-145*U)*81)/U);
        bounce(p,-sign*166,-195,((abs(p->x)-52*U)*166+(p->y-165*U)*195)/U);
        bounce(p,-sign*60,-249,((abs(p->x)-30*U)*60+(p->y-178*U)*249)/U);
        bounce(p,0,-U,p->y-180*U);
    }
}

static inline void collide(grain_t *a,grain_t *b)
{
    int dx=a->x-b->x,dy=a->y-b->y;
    if (abs(dx)>=DIAMETER || abs(dy)>=DIAMETER) return;
    int d=dx*dx+dy*dy;
    if (d>=DIAMETER*DIAMETER) return;
    if (!d) {dx=1;d=1;}
    // A power-of-two upper bound converges within one subpixel in four iterations.
    int len=1<<((33-__builtin_clz((unsigned)d))/2);
    for (int k=0;k<4;k++) len=(len+d/len)/2;
    int nx=dx*U/len,ny=dy*U/len;
    int push=(DIAMETER-len+1)/2;
    int px=nx*push/U,py=ny*push/U;
    a->x+=px;a->y+=py;
    b->x-=px;b->y-=py;
    int vx=a->vx-b->vx,vy=a->vy-b->vy;
    int speed=(nx*vx+ny*vy)/U;
    if (speed>=0) return;
    int normal=-speed*(speed< -98 ? 173:131)/U;
    int friction=bound((vy*nx-vx*ny)/1600,-normal*33/U,normal*33/U);
    int ix=(normal*nx+friction*ny)/U,iy=(normal*ny-friction*nx)/U;
    a->vx+=ix;a->vy+=iy;
    b->vx-=ix;b->vy-=iy;
}

static void simulate(feed_jar_t *j,const motion_t *m)
{
    float side=m->valid ? m->side:0,down=m->valid ? m->down:1;
    float x=m->valid ? m->linear_x:0,y=m->valid ? m->linear_y:0;
    j->shake_x+=0.36f*(limit(x,-2.3f,2.3f)-j->shake_x);
    j->shake_y+=0.36f*(limit(y,-2.3f,2.3f)-j->shake_y);
    float spin=m->valid ? limit(m->spin,-9,9):0;
    float alpha=limit((spin-j->spin)*22,-65,65);
    j->spin+=0.22f*(spin-j->spin);
    float target=j->side ? j->side*limit(0.62f+(0.616f-down)*0.46f,0.60f,1):0;
    if (j->manual) target=j->side*0.90f;
    else if (j->side) {
        // Project inertia and wrist rotation onto the open lip, retaining short outward impulses.
        float turn=j->side*spin;
        float push=j->side*x*0.82f-y*0.57f;
        float drive=push+turn*0.15f;
        // During a sustained shake gravity can lag behind the vertical acceleration.
        bool upright=m->down+y>0.87f && y>0.4f && drive<0.14f;
        if (turn< -1.6f || drive< -0.38f || upright) {
            j->boost=0;
            j->brake_until=j->tick+56;
        } else {
            float peak=limit((drive-0.14f)*1.22f,0,1);
            if (peak>0.22f) j->brake_until=0;
            j->boost=fmaxf(peak,j->boost*0.955f);
        }
        target=j->side*fminf(1,fabsf(target)+j->boost*0.35f);
    }
    j->speed+=(target-j->lid)*430*dt;
    j->speed-=j->speed*30*dt;
    j->lid=limit(j->lid+j->speed*dt,-1,1);
    // Project the pouring plane into the screen as the wrist tips the bottle.
    float pouring=limit(fabsf(j->lid)*1.9f,0,1);
    float shoulder=j->manual ? 0.34f:limit(0.29f+0.68f*down,0.22f,0.73f);
    float gx=side*(1-pouring)+j->side*shoulder*pouring;
    float gy=down*(1-pouring)-pouring*(j->manual ? 1.65f:1.0f+j->boost);
    j->gx+=0.21f*(gx-j->gx);
    j->gy+=0.21f*(gy-j->gy);
    // Convert acceleration once per step. The inner loop runs on a soft-float target.
    int ax=lroundf((2050*j->gx+(4850-3700*pouring)*j->shake_x)*dt*dt*U);
    int ay=lroundf((2050*j->gy+3550*j->shake_y)*dt*dt*U);
    int turn=lroundf(alpha*dt*dt*65536);
    int radial=lroundf(j->spin*j->spin*0.44f*dt*dt*65536);
    int guide=lroundf(pouring*33*dt*dt*65536);
    for (unsigned i=0;i<j->count;i++) {
        grain_t *p=j->grains+i;
        int rx=p->x,ry=p->y-128*U;
        int fx=ax+(turn*ry+radial*rx)/65536;
        int fy=ay+(-turn*rx+radial*ry)/65536;
        if (p->y<106*U && j->side) fx+=bound((j->side*25*U-rx)*guide/65536,-24,24);
        p->vx=bound((p->vx+fx)*254/U,-1188,1188);
        p->vy=bound((p->vy+fy)*254/U,-1085,1085);
        p->x+=p->vx;p->y+=p->vy;
        walls(p);
    }
    for (int pass=0;pass<3;pass++) {
        for (unsigned i=1;i<j->count;i++)
            for (unsigned k=0;k<i;k++) collide(j->grains+i,j->grains+k);
        for (unsigned i=0;i<j->count;i++) walls(j->grains+i);
    }
    int high=0,lean=0;
    for (unsigned i=0;i<j->count;i++) {
        int weight=bound(136*U-j->grains[i].y,0,29*U)/U;
        high+=weight;
        lean+=weight*(j->grains[i].x/U);
    }
    float avoid=limit(high/(29.f*15),0,1);
    float gaze=side*5-avoid*limit(lean/(high+29.f)*0.27f,-10,10);
    j->look_x+=0.095f*(gaze-j->look_x);
    j->look_y+=0.10f*(avoid*30-j->look_y);
    for (int i=0;i<JAR_TRAIL;i++) {
        spill_t *p=j->spill+i;
        if (!p->side) continue;
        if (p->y>62 && p->vy<0) {
            p->x+=dt*limit((p->side*35-p->x)*40,-460,460);
        } else p->x+=dt*p->vx;
        p->vy+=dt*1670;
        p->y+=dt*p->vy;
        if (p->y>=176 || fabsf(p->x)>124) p->side=0;
    }
}

static bool eject(feed_jar_t *j,float rate,unsigned lane)
{
    int idx=-1;
    int best=INT32_MAX;
    for (unsigned i=0;i<j->count;i++) {
        const grain_t *p=j->grains+i;
        int x=j->side*p->x;
        if (x<7*U || x>41*U || p->y>(lane ? 99:86)*U) continue;
        int distance=p->y+90*abs(x-26*U)/U;
        if (distance<best) {idx=i;best=distance;}
    }
    if (idx<0) return false;
    int slot=0;
    while (slot<JAR_TRAIL && j->spill[slot].side) slot++;
    if (slot==JAR_TRAIL) return false;
    grain_t g=j->grains[idx];
    float kick=j->boost*90;
    float vx=178+rate*93+kick+g.tint*14+lane*32;
    j->spill[slot]=(spill_t){g.x/(float)U,g.y/(float)U,j->side*vx,
                              -318.0f-15*g.tint+lane*25,g.tint,j->side};
    // Recycle the visible grains at the base. The display pool is independent of supply.
    int col=(int)((j->cycle++*5)%7)-3;
    j->grains[idx]=(grain_t){.x=(col*11-j->side*5)*U,.y=(165-4*(int)lane)*U,
                           .vy=-185,.tint=g.tint};
    return true;
}

static unsigned release(feed_jar_t *j,const motion_t *m,uint32_t now)
{
    if (!j->side || j->side*j->lid<0.5f || pending(j->brake_until,now)) return 0;
    float rate=limit((0.616f-m->down)*1.62f,0,1);
    float rest=(1-rate)*(1-j->boost);
    uint32_t interval=j->manual ? 106:78+(uint32_t)(376*rest*rest);
    if (j->released_at && now-j->released_at<interval) return 0;
    unsigned limit_count=j->manual ? 1:1+(j->boost>0.32f)+(j->boost>0.74f);
    unsigned sent=0;
    while (sent<limit_count && eject(j,rate,sent)) sent++;
    if (sent) {
        j->happy_until=now+365;
        j->released_at=now;
        if (j->manual && !--j->manual) j->side=0;
    }
    return sent;
}

unsigned jar_step(feed_jar_t *j,const motion_t *m,uint32_t now,bool enabled,bool connected,bool ready)
{
    if (!enabled || j->connected!=connected || (!m->valid && !j->manual)) {
        jar_cancel(j);
        j->connected=connected;
    }
    if (enabled) gate(j,m,now);
    if (!enabled) {
        j->tick=now;
        j->active=false;
        j->lid=j->speed=0;
        memset(j->spill,0,sizeof(j->spill));
        return false;
    }
    if (!j->active || now-j->tick>64) {
        j->spin=j->shake_x=j->shake_y=0;
        j->tick=now;
        j->active=true;
    }
    if (now-j->tick>=JAR_STEP_MS) {
        if (now-j->tick>=2*JAR_STEP_MS) j->tick=now-JAR_STEP_MS;
        simulate(j,m);
        j->tick+=JAR_STEP_MS;
    }
    return ready ? release(j,m,now):0;
}

void jar_snapshot(const feed_jar_t *j,jar_frame_t *out,uint32_t now)
{
    out->count=j->count;
    out->look_x=lroundf(j->look_x);
    out->look_y=lroundf(j->look_y);
    out->airborne=0;
    out->gate=lroundf(j->lid*6);
    out->happy=pending(j->happy_until,now);
    out->flowing=j->side!=0;
    for (unsigned i=0;i<j->count;i++) {
        const grain_t *p=j->grains+i;
        out->grains[i]=(grain_pose_t){(p->x+(p->x<0 ? -U/2:U/2))/U,(p->y+U/2)/U,p->tint};
    }
    for (int i=0;i<JAR_TRAIL;i++) {
        const spill_t *p=j->spill+i;
        if (p->side)
            out->grains[j->count+out->airborne++]=(grain_pose_t){lroundf(p->x),lroundf(p->y),p->tint};
    }
}
