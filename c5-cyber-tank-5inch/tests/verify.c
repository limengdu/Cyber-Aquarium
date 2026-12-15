#include "tank_frame.h"
#include "lagoon_art.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static uint16_t shown[PANEL_W*PANEL_H],reference[PANEL_W*PANEL_H];
static uint16_t strip[PANEL_W*STRIP_ROWS];
static uint8_t atlas[ART_SIZE],packed[ART_SIZE];
static tank_frame_t frame,clean;
static aqua_transfer_t transfer;
static tank_view_t view;
static unsigned long area;
static unsigned renders;

static bool save(const aqua_inventory_t *inventory,void *ctx)
{
    (void)ctx;
    return inventory->count<=AQUA_MAX_FISH;
}

static void capture(const char *path)
{
    FILE *file=fopen(path,"wb");
    assert(file && fwrite(shown,1,sizeof(shown),file)==sizeof(shown));
    assert(!fclose(file));
}

static unsigned display(void)
{
    tank_area_t windows[MAX_WINDOWS];
    unsigned pixels=0;
    for (int b=0;b<BAND_COUNT;b++) {
        unsigned count=tank_windows(&frame,b,windows);
        assert(count<=MAX_WINDOWS);
        for (unsigned i=0;i<count;i++) {
            tank_area_t a=windows[i];
            assert(a.left>=0 && a.right<=PANEL_W && a.left<a.right);
            assert(!i || windows[i-1].right+MERGE_GAP<a.left);
            assert(a.top>=b*STRIP_ROWS && a.bottom<=(b+1)*STRIP_ROWS && a.top<a.bottom);
            tank_compose(&frame,strip,&a);
            for (int r=a.top;r<a.bottom;r++) {
                int pos=r*PANEL_W+a.left;
                memcpy(shown+pos,strip+(r-a.top)*(a.right-a.left),(a.right-a.left)*sizeof(*shown));
            }
            pixels+=(a.bottom-a.top)*(a.right-a.left);
        }
    }
    return pixels;
}

static void update(void)
{
    tank_render(&frame,&view);
    unsigned pixels=display();
    if (!renders) assert(pixels==PANEL_W*PANEL_H);
    else area+=pixels;
    renders++;
    tank_frame_init(&clean,atlas);
    tank_render(&clean,&view);
    for (int y=0;y<PANEL_H;y+=STRIP_ROWS) {
        tank_area_t full={0,y,PANEL_W,y+STRIP_ROWS};
        tank_compose(&clean,reference+y*PANEL_W,&full);
    }
    assert(!memcmp(reference,shown,sizeof(shown)));
}

static void check_water(uint32_t start)
{
    tank_scene_t s={.oxygen=86};
    aqua_inventory_t db={0};
    for (int i=0;i<ALGAE;++i) s.algae[i]=3+i%5;
    tank_step(&s,&db,start);
    aqua_status_t base=tank_status(&s);
    assert(base.oxygen==86 && base.clarity==60);
    for (unsigned k=1;k<=420;k++) {
        if (k<140 && k%3==0) tank_action(&s,TOSS,&(aqua_action_t){.amount=3,.kind=1});
        tank_step(&s,&db,start+k*33);
    }
    for (int i=0;i<PARTICLES;i++) assert(s.specks[i].life<=0);
    for (unsigned i=1;i<=10;i++) {
        uint32_t at=start+360000*i;
        tank_step(&s,&db,at-1);
        aqua_status_t before=tank_status(&s);
        assert(before.oxygen==87-i && before.clarity==61-i);
        tank_step(&s,&db,at);
        aqua_status_t after=tank_status(&s);
        assert(after.oxygen==86-i && after.clarity==60-i);
    }
    tank_step(&s,&db,start+7200000);
    assert(tank_status(&s).oxygen==66 && tank_status(&s).clarity==40);
    tank_step(&s,&db,start+36000000);
    assert(tank_status(&s).oxygen==12 && tank_status(&s).clarity==0);
}

static float spread(const tank_scene_t *s)
{
    float sum=0;
    for (unsigned i=0;i<s->count;i++) sum+=fabsf(s->swimmers[i].x-TANK_W/2);
    return sum/s->count;
}

static void check_school(aqua_inventory_t db)
{
    tank_scene_t s={.oxygen=86};
    tank_sync(&s,&db);
    uint32_t now=1000;
    for (int i=0;i<30;i++) tank_step(&s,&db,now+=33);
    float roaming=spread(&s);
    unsigned offered=0;
    for (int i=0;i<60;i++) {
        if (i%4==0) {
            tank_action(&s,TOSS,&(aqua_action_t){.x=512,.amount=1});
            offered++;
        }
        tank_step(&s,&db,now+=33);
        if (i==29) {
            assert(spread(&s)<roaming*0.7f);
            for (unsigned j=0;j<s.count;j++) assert(fabsf(s.swimmers[j].x-TANK_W/2)<95);
        }
    }
    unsigned eaten=0,participants=0;
    for (unsigned i=0;i<s.count;i++) {
        eaten+=db.fish[i].xp;
        participants+=db.fish[i].xp>0;
    }
    assert(eaten>=4 && eaten<=offered && participants>=2);
    for (int i=0;i<460;i++) tank_step(&s,&db,now+=33);
    assert(!s.feeding && s.scatter_until && spread(&s)>roaming*0.7f);
    eaten=0;
    for (unsigned i=0;i<s.count;i++) eaten+=db.fish[i].xp;
    assert(eaten<=offered && tank_status(&s).clarity==100);
    fprintf(stderr,"PASS: school, %u fish took %u of %u pellets, 86/60 to 76/50 after one hour\n",
            participants,eaten,offered);
}

int main(int argc,char **argv)
{
    bool movie=argc==3 && !strcmp(argv[2],"--movie");
    assert(argc==2 || movie);
    FILE *f=fopen(argv[1],"rb");
    assert(f);
    size_t length=fread(packed,1,sizeof(packed),f);
    assert(feof(f) && !fclose(f));
    uLongf out=ART_SIZE;
    assert(uncompress(atlas,&out,packed,length)==Z_OK && out==ART_SIZE);
    tank_frame_init(&frame,atlas);
    tank_color_check(&frame);
    assert(display()==PANEL_W*PANEL_H);
    capture("bars.raw");
    tank_frame_init(&frame,atlas);
    transfer.persist=save;
    transfer.capacity=AQUA_MAX_FISH;
    tank_seed(&transfer,(uint8_t[6]){1,2,3,4,5,6});
    tank_scene_t *s=&view.scene;
    for (int x=0;x<=1024;x+=512) {
        tank_scene_t scene={0};
        tank_action(&scene,TOSS,&(aqua_action_t){.x=x,.amount=1});
        speck_t *grain=&scene.specks[0];
        assert(grain->x*2==PANEL_W/2 && grain->y<0 && !scene.splash_until);
        assert(!scene.specks[1].life);
        for (int tick=0;tick<15 && !scene.splash_until;tick++) {
            float speed=grain->vy;
            tank_step(&scene,&transfer.db,1000+tick*33);
            if (scene.splash_until) assert(grain->vy<speed);
            else assert(grain->vy>speed);
        }
        assert(scene.splash_until && abs(scene.splash_x-PANEL_W/2)<16);
    }
    aqua_inventory_t fresh=transfer.db;
    tank_sync(s,&transfer.db);
    s->oxygen=86;
    view.link.channel=149;
    for (int i=0;i<ALGAE;++i) s->algae[i]=3+i%5;
    assert(s->count==6 && tank_nearest(s,512));
    bool ate=false;
    float oxygen=0;
    aqua_fish_t caught={0};
    for (int k=0;k<520;++k) {
        uint32_t now=1000+33*k;
        if (k==35) view.link.live=true;
        if (k>=37 && k<=76 && (k-37)%3==0) {
            tank_action(s,TOSS,&(aqua_action_t){.x=1024,.amount=1});
            if (k==37) assert(s->specks[0].life>0 && s->specks[0].kind==0);
        }
        if (k==109) {
            oxygen=s->oxygen;
            tank_action(s,BUBBLE,&(aqua_action_t){.x=512,.amount=26});
            assert(s->air_left==26);
        }
        if (k==136) assert(s->air_left==0 && s->oxygen>oxygen+9);
        if (k>=153 && k<=188) {
            uint8_t first=s->algae[0];
            unsigned x=k<161 ? 0:k<=165 ? 22*(k-160):k<=170 ? 22*(170-k):56*(k-170);
            tank_pose(s,&(aqua_pose_t){.tool=TOOL_SCRUB,.x=x,.y=255,.active=true},now);
            if (k<161) assert(s->algae[0]==first);
            if (k==165) assert(s->algae[0]<3);
            if (k==174) assert(!s->algae[0]);
        }
        if (k>=201 && k<209) {
            tank_pose(s,&(aqua_pose_t){.tool=TOOL_FISH,.x=512,.active=true},now);
        }
        if (k==209) {
            uint64_t id=tank_nearest(s,512);
            assert(id);
            unsigned index=0;
            while (index<transfer.db.count && transfer.db.fish[index].uid!=id) ++index;
            assert(index<transfer.db.count);
            caught=transfer.db.fish[index];
            transfer.db.fish[index]=transfer.db.fish[--transfer.db.count];
            tank_sync(s,&transfer.db);
            assert(s->count==5 && s->lift_until);
        }
        if (k==237) {
            transfer.db.fish[transfer.db.count++]=caught;
            tank_sync(s,&transfer.db);
            assert(s->count==6 && s->swimmers[5].uid==caught.uid && s->swimmers[5].x==TANK_W/2);
        }
        if (k==295) {
            memset(s->algae,0,sizeof(s->algae));
            s->oxygen=100;
            tank_action(s,BUBBLE,&(aqua_action_t){.amount=14});
        }
        if (k==398) {
            tank_action(s,TOSS,&(aqua_action_t){.x=500,.kind=2,.amount=8});
        }
        tank_step(s,&transfer.db,now);
        if (k==200) assert(!s->active);
        for (unsigned i=0;i<s->count;++i) {
            swimmer_t a=s->swimmers[i];
            assert(a.x>=0 && a.x<TANK_W && a.y>=0 && a.y<TANK_H);
            if (a.happy) ate=true;
        }
        if (k<255 || k%5==0) {
            update();
            if (movie && k<255) assert(fwrite(shown,1,sizeof(shown),stdout)==sizeof(shown));
            if (k==3) capture("start.raw");
            if (k==33) capture("aquarium.raw");
            if (k==60) capture("live.raw");
            if (k==82) capture("eat.raw");
            if (k==140) capture("air.raw");
            if (k==177) capture("scrub.raw");
            if (k==215) capture("net.raw");
            if (k==241) capture("return.raw");
            if (k==380) capture("swim.raw");
            if (k==465) capture("glow.raw");
        }
    }
    assert(ate);
    update();
    update();
    assert(frame.changes==0 && display()==0);
    for (int edge=0;edge<=1024;edge+=1024) {
        tank_action(s,TOSS,&(aqua_action_t){.x=edge,.amount=12});
        update();
        tank_pose(s,&(aqua_pose_t){.tool=TOOL_SCRUB,.x=edge,.y=edge,.active=true},s->now);
        update();
    }
    s->active=false;
    s->splash_until=s->ripple_until=0;
    memset(s->specks,0,sizeof(s->specks));
    s->count=0;
    view.link.live=false;
    update();
    capture("empty.raw");
    tank_pose(s,&(aqua_pose_t){.tool=TOOL_FEED,.x=1024,.active=true},s->now);
    update();
    assert(s->marker.x==TANK_W/2 && frame.changes==0 && display()==0);
    s->active=false;
    // Sweep both clipped edges and exercise strips with several disjoint changes.
    s->count=AQUA_MAX_FISH;
    for (unsigned i=0;i<s->count;i++) s->fish[i]=transfer.db.fish[i%transfer.db.count];
    for (int k=0;k<45;k++) {
        for (unsigned i=0;i<s->count;i++) {
            swimmer_t *p=&s->swimmers[i];
            p->x=i%2 ? TANK_W-1-k:k;
            p->y=(i/2)*69+k%31;
            p->facing=(k+i)%2 ? -1:1;
        }
        s->oxygen=(k*13)%101;
        view.link.live=k%2==0;
        update();
    }
    s->count=0;
    update();
    check_water(0);
    check_water(UINT32_MAX-355111);
    check_school(fresh);
    fprintf(stderr,"PASS: %u frames, average display update %.1f%%; feed, air, clean, net, empty, full reference match\n",
           renders,100.0*area/(renders-1)/PANEL_W/PANEL_H);
}
