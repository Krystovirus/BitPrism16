// Headless test with gba-duo's own generated test cartridges.
#include <libretro.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
extern void retro_bp_enable_tap(bool enabled);
extern const uint32_t* retro_bp_planes_v1(unsigned,unsigned);
extern unsigned retro_gbads_companion_kind(void);
static bool wide, gb, tap, dual, rooms, extended;
static unsigned distinct;
static unsigned frame, count[5], comp, visible;
static uint32_t hash;
static bool env(unsigned k,void* arg) {
    if(k==RETRO_ENVIRONMENT_SET_PIXEL_FORMAT || k==RETRO_ENVIRONMENT_SET_VIDEO_VIEWS) return true;
    if(k==RETRO_ENVIRONMENT_GET_VIDEO_VIEWS_STATUS){*(unsigned*)arg=RETRO_VIDEO_VIEWS_STATUS_PRESENTS;return true;}
    if(k==RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE){*(bool*)arg=true;return true;}
    if(k!=RETRO_ENVIRONMENT_GET_VARIABLE)return false;
    struct retro_variable* v=arg;
    if(!strcmp(v->key,"gbads_second_screen"))v->value=dual?"enabled":"disabled";
    else if(!strcmp(v->key,"gbads_wide_view"))v->value=wide?"16:9":"disabled";
    else if(!strcmp(v->key,"gbads_views"))v->value="enabled";
    else return false;
    return true;
}
static void video(const void* buf,unsigned w,unsigned h,size_t pitch) {
    bool twin=rooms && retro_gbads_companion_kind()==3;
    assert(h==640 && w==(wide&&!twin?(gb?512:568):480));
    if(twin && memcmp(buf,(const uint8_t*)buf+pitch*320,pitch*320))distinct++;
    const unsigned sw=gb?(wide?256:160):w/2,sh=gb?144:160;
    const uint32_t* raw=retro_bp_planes_v1(sw,sh);
    if(!tap)assert(!raw);
    if(raw) {
        ++visible;
        for(int k=0;k<5;k++)for(unsigned i=0;i<sw*sh;i++)count[k]+=raw[k*284*160+i]>>31;
    }
    if(retro_gbads_companion_kind())comp++;
    hash=2166136261u;
    for(unsigned y=0;y<320;y++){
        const uint32_t* p=(const uint32_t*)((const uint8_t*)buf+y*pitch);
        for(unsigned x=0;x<w;x++)hash=(hash^p[x])*16777619u;
    }
}
static size_t sound(const int16_t* p,size_t n){(void)p;return n;}
static void poll(void){}
static int16_t input(unsigned p,unsigned d,unsigned i,unsigned key){
    if(extended) {
        if(key==RETRO_DEVICE_ID_JOYPAD_START)return frame%120>=30 && frame%120<33;
        if(key==RETRO_DEVICE_ID_JOYPAD_A)return frame%45<5;
    }
    return key==RETRO_DEVICE_ID_JOYPAD_RIGHT && frame>=66 && frame<91;
}
int main(int argc,char** argv){
    assert(argc>=2);
    gb=!strstr(argv[1],".gba");
    dual=argc>2; extended=argc>3;
    rooms=strstr(argv[1],"rooms")!=NULL;
    retro_set_environment(env); retro_set_video_refresh(video);
    retro_set_input_state(input); retro_set_input_poll(poll); retro_set_audio_sample_batch(sound);
    retro_init();
    uint32_t ref[1500]; unsigned frames=extended?1500:180;
    for(int run=0;run<2;run++) {
        wide=false;
        struct retro_game_info rom={.path=argv[1]};
        assert(retro_load_game(&rom));
        tap=run!=0;
        retro_bp_enable_tap(tap);
        for(frame=0;frame<frames;frame++){
            wide=frame>=35 && frame<frames-35;
            retro_run();
            if(!run)ref[frame]=hash;
            else if(hash!=ref[frame]){fprintf(stderr,"Mismatch %u %x %x\n",frame,hash,ref[frame]);return 2;}
        }
        size_t n=retro_serialize_size();assert(n);
        void* st=malloc(n);assert(st && retro_serialize(st,n));
        retro_run(); uint32_t first=hash;
        retro_run();assert(retro_unserialize(st,n));
        retro_run();assert(first==hash);
        free(st);retro_unload_game();
    }
    retro_deinit();
    printf("PASS %s %u identical primary frames, 2 state round trips, taps %u, BG0..3 + OBJ %u %u %u %u %u, companion %u\n",argv[1],frames,visible,count[0],count[1],count[2],count[3],count[4],comp);
    if(rooms) {assert(distinct>250); printf("Twin distinct pairs %u\n",distinct);}
    else assert(visible && (count[0]||count[1]||count[2]||count[3]));
    if(dual && !extended)assert(comp>200);
    if(strstr(argv[1],"G-ZERO")){assert(comp>100); assert(visible>=frames);}
    if(!gb && !extended)assert(count[4]>0);
}
