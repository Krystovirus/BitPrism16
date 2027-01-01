#include "third_party/libretro/libretro.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <stdarg.h>
#include <dlfcn.h>
#include <unistd.h>
#include <sys/stat.h>
static const char* dir;
static int sync_mode, view_on=1, phase_report=1, fno, map_frame=-1, view_count, vid_count;
static int hot, enabled=1, got_before_detach, got_after_attach, got_off, primary_preserved=1, primary_on;
static unsigned crop[4] = {0,320,480,320};
static int (*shown)(bool*);
static uint32_t last[3];
static void logger(enum retro_log_level l,const char* s,...) { (void)l; va_list a; va_start(a,s);vfprintf(stderr,s,a);va_end(a); }
static bool env(unsigned cmd,void* data){
 switch(cmd){
 case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback*)data)->log=logger;return true;
 case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
 case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char**)data=dir;return true;
 case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: return *(enum retro_pixel_format*)data==RETRO_PIXEL_FORMAT_XRGB8888;
 case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned*)data=2;return true;
 case RETRO_ENVIRONMENT_GET_VARIABLE:{struct retro_variable* v=data;v->value=NULL;if(!strcmp(v->key,"gbads_background_captures"))v->value=sync_mode?"disabled":"enabled";else if(!strcmp(v->key,"gbads_second_screen"))v->value=enabled?"enabled":"disabled";else if(!strcmp(v->key,"gbads_views"))v->value=view_on?"enabled":"disabled";else if(!strcmp(v->key,"gbads_map_refresh"))v->value="60";else if(!strcmp(v->key,"gbads_screens"))v->value="game_top";else if(!strcmp(v->key,"gbads_bios"))v->value="disabled";else if(!strcmp(v->key,"gbads_solar_level"))v->value="5";fprintf(stderr,"option %s=%s\n",v->key,v->value?v->value:"<default>");return !!v->value;}
 case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool*)data=hot && (fno==60 || fno==260 || fno==360);return true;
 case RETRO_ENVIRONMENT_GET_VIDEO_VIEWS_STATUS: *(unsigned*)data=view_on?RETRO_VIDEO_VIEWS_STATUS_PRESENTS:0;return true;
 case RETRO_ENVIRONMENT_SET_VIDEO_VIEWS:{const struct retro_video_views* v=data;view_count=v->num_views;if(v->num_views==2){const struct retro_video_view* t=&v->views[1];crop[0]=t->x;crop[1]=t->y;crop[2]=t->width;crop[3]=t->height;}return true;}
 case RETRO_ENVIRONMENT_GET_EXECUTION_PHASE: if(!phase_report)return false; if(data)*(enum retro_execution_phase*)data=RETRO_EXECUTION_PHASE_RETAINED;return true;
 case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2: case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS: return true;
 default: return false;
 }}
static void video(const void* ptr,unsigned w,unsigned h,size_t pitch){
 if(!ptr || crop[2]!=480 || crop[3]!=320 || crop[0]+120>=w || crop[1]+48>=h)return;
 const uint8_t* src=ptr; uint32_t color[3]; bool dim=false;
 unsigned xs[3]={96,112,96},ys[3]={32,32,48};
 for(int i=0;i<3;i++){memcpy(&color[i],src+(crop[1]+ys[i])*pitch+(crop[0]+xs[i])*4,4);color[i]&=0xffffff;}
 ++vid_count;
 bool chk=color[0]==0xffffff && color[1]==color[2] && color[1]!=0xffffff && ((color[1]&255)>160) && ((color[1]&0xff0000)<0x100000) && ((color[1]&0xff00)<0x1000);
 // A nonblank checkerboard is verified at the pixel level (not inferred from map ABI).
 if(chk&&map_frame<0)map_frame=fno;
 if(hot) {
   uint32_t top[3];
   for(int i=0;i<3;i++){memcpy(&top[i],src+ys[i]*pitch+xs[i]*4,4);top[i]&=0xffffff;}
   bool topchk=top[0]==0xffffff && top[1]==top[2] && top[1]!=0xffffff && ((top[1]&255)>160) && ((top[1]&0xff0000)<0x100000) && ((top[1]&0xff00)<0x1000);
   if(fno>=205 && fno<260 && topchk)primary_on=1;
   if(fno>=260 && fno<440 && !topchk)primary_preserved=0;
   if(fno>=60&&fno<195&&chk)got_before_detach=1;
   if(fno>=260&&fno<360&&chk)primary_preserved=0;
   if(fno>=265&&fno<360&&!chk&&shown){bool d;got_off|=shown(&d)==0;}
   if(fno>=360&&chk)got_after_attach=1;
   if(fno==260||fno==360||fno==440||fno==450)fprintf(stderr,"PRIMARY %d checker=%d colors=%06x,%06x,%06x\n",fno,topchk,top[0],top[1],top[2]);
 }
 if(fno<3 || !(fno%60) || memcmp(last,color,sizeof(color)))fprintf(stderr,"frame %d views=%d %ux%u pitch=%zu shown=%d checker=%d colors=%06x,%06x,%06x\n",fno,view_count,w,h,pitch,shown?shown(&dim):-1,chk,color[0],color[1],color[2]);memcpy(last,color,sizeof(color));
}
static size_t audio(const int16_t* p,size_t n){(void)p;return n;}
static void sample(int16_t l,int16_t r){(void)l;(void)r;}
static void poll(void){}
static int16_t input(unsigned p,unsigned d,unsigned i,unsigned k){(void)p;(void)d;(void)i;(void)k;return hot && p==0 && d==RETRO_DEVICE_JOYPAD && i==0 && k==RETRO_DEVICE_ID_JOYPAD_SELECT && ((fno>=200&&fno<204)||(fno>=445&&fno<449)) ? 1:0;}
#define LOAD(name, ret, ...) ret (*name)(__VA_ARGS__) = (ret(*)(__VA_ARGS__))dlsym(lib,#name); if(!name){fprintf(stderr,"missing %s: %s\n",#name,dlerror());return 2;}
int main(int argc,char**argv){
 if(argc<4){fprintf(stderr,"usage: %s /abs/libgbaduo_core.so /abs/gbads-test-map.gbc /abs/empty-testdir [sync:0/1] [sleep_us] [frames] [views:0/1] [phase:0/1]\n",argv[0]);return 2;}
 dir=argv[3]; mkdir(dir,0777); sync_mode=argc>4?atoi(argv[4]):0;int nap=argc>5?atoi(argv[5]):10000,frames=argc>6?atoi(argv[6]):600; if(argc>7)view_on=atoi(argv[7]);if(argc>8)phase_report=atoi(argv[8]); if(argc>9)hot=atoi(argv[9]); if(hot)enabled=0;
 void* lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL); if(!lib){fprintf(stderr,"%s\n",dlerror());return 2;}
 LOAD(retro_set_environment,void,retro_environment_t);
 LOAD(retro_set_video_refresh,void,retro_video_refresh_t);
 LOAD(retro_set_audio_sample,void,retro_audio_sample_t);
 LOAD(retro_set_audio_sample_batch,void,retro_audio_sample_batch_t);
 LOAD(retro_set_input_poll,void,retro_input_poll_t);
 LOAD(retro_set_input_state,void,retro_input_state_t);
 LOAD(retro_init,void,void);
 LOAD(retro_deinit,void,void);
 LOAD(retro_load_game,bool,const struct retro_game_info*);
 LOAD(retro_unload_game,void,void);
 LOAD(retro_run,void,void);
 LOAD(retro_get_system_info,void,struct retro_system_info*);
 void (*trace)(const char*)=(void(*)(const char*))dlsym(lib,"retro_gbads_test_trace");
 shown=(int(*)(bool*))dlsym(lib,"retro_gbads_test_shown");
 struct retro_system_info info={0};retro_get_system_info(&info);fprintf(stderr,"core %s %s\n",info.library_name,info.library_version);
 retro_set_environment(env);retro_set_video_refresh(video);retro_set_audio_sample(sample);retro_set_audio_sample_batch(audio);retro_set_input_poll(poll);retro_set_input_state(input);retro_init();if(trace)trace(dir);
 struct retro_game_info game={.path=argv[2]};if(!retro_load_game(&game)){fprintf(stderr,"load failed\n");return 2;}
 for(fno=1;fno<=frames;fno++){if(hot && (fno==60||fno==360))enabled=1;if(hot&&fno==260)enabled=0;retro_run();if(nap>0)usleep(nap);}
 retro_unload_game();retro_deinit();fprintf(stderr,"SUMMARY sync=%d delay=%d phase=%d view=%d frames=%d vids=%d map_frame=%d\n",sync_mode,nap,phase_report,view_on,frames,vid_count,map_frame);
 if(hot){fprintf(stderr,"HOT before=%d detached_off=%d after=%d primary_on=%d preserved=%d\n",got_before_detach,got_off,got_after_attach,primary_on,primary_preserved);return !(got_before_detach&&got_off&&got_after_attach&&primary_on&&primary_preserved);}return map_frame>=0?0:3;
}
