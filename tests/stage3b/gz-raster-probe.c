/* Synthetic pixel-exact live GBC HUD split and fallback test. No retail data. */
#include "libretro.h"
#include <assert.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define N 220
static int fno, wide, mode, enabled=1, presented=1, upd;
static const char* dir;
static unsigned width, height; static unsigned (*kind)(void);
static uint32_t base[N][256*144]; static unsigned split_count, menu_count, unplug_count, disabled_count, changes, restores;
static uint32_t last_hud[160*32]; static bool first_hud;
static bool env(unsigned cmd,void* data){
 switch(cmd){
 case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:*(const char**)data=dir;return true;
 case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:return *(enum retro_pixel_format*)data==RETRO_PIXEL_FORMAT_XRGB8888;
 case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:*(unsigned*)data=2;return true;
 case RETRO_ENVIRONMENT_GET_VARIABLE:{struct retro_variable*v=data;v->value=NULL;if(!strcmp(v->key,"gbads_background_captures"))v->value="disabled";else if(!strcmp(v->key,"gbads_second_screen"))v->value=mode? (enabled?"enabled":"disabled"):"disabled";else if(!strcmp(v->key,"gbads_views"))v->value="enabled";else if(!strcmp(v->key,"gbads_wide_view"))v->value=wide?"16:9":"disabled";else if(!strcmp(v->key,"gbads_screens"))v->value="game_top";return !!v->value;}
 case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:*(bool*)data=upd;upd=0;return true;
 case RETRO_ENVIRONMENT_GET_VIDEO_VIEWS_STATUS:*(unsigned*)data=presented?RETRO_VIDEO_VIEWS_STATUS_PRESENTS:0;return true;
 case RETRO_ENVIRONMENT_SET_VIDEO_VIEWS:case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:return true;
 default:return false;
 }}
static void video(const void* ptr,unsigned w,unsigned h,size_t pitch){
 assert(ptr&&h==640&&w==(wide?512u:480u)&&pitch>=w*4);width=wide?256:160;height=144;
 unsigned start_x=(w-width*2)/2, start_y=16; const uint32_t* b=ptr; unsigned stride=pitch/4;
 #define P(x,y) (b[(y)*stride+(x)]&0xffffff)
 uint32_t* ref=base[fno];
 if(!mode){for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++)ref[y*width+x]=P(start_x+x*2,start_y+y*2);return;}
 unsigned actual=kind(); bool split=actual==2;
 if(mode==2) assert(!split); // production whitelist rejects synthetic fixture
 if(split){
  assert(enabled&&presented); ++split_count;
  for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++){
   uint32_t p=P(start_x+x*2,start_y+y*2);uint32_t expected=(y<16||y>=128)?0:ref[(y-16)*width+x];
   if(p!=expected){fprintf(stderr,"main mismatch frame=%d %u %u %06x != %06x\n",fno,x,y,p,expected);abort();}
  }
  unsigned center=(width-160)/2, ox=(w-480)/2, oy=320+(320-96)/2;
  uint32_t hud[160*32];for(unsigned y=0;y<32;y++)for(unsigned x=0;x<160;x++){
   uint32_t expected=ref[(112+y)*width+center+x];hud[y*160+x]=expected;
   for(unsigned dy=0;dy<3;dy++)for(unsigned dx=0;dx<3;dx++)assert(P(ox+x*3+dx,oy+y*3+dy)==expected);
  }
  if(first_hud&&memcmp(last_hud,hud,sizeof(hud)))++changes;
  first_hud=true;memcpy(last_hud,hud,sizeof(hud));
 }else{
  ++restores;if(!presented)++unplug_count;if(!enabled)++disabled_count;if(presented&&enabled&&fno>=80&&fno<120)++menu_count;
  for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++) if(P(start_x+x*2,start_y+y*2)!=ref[y*width+x]){fprintf(stderr,"fallback mismatch %d %u %u\n",fno,x,y);abort();}
 }
}
static size_t audio(const int16_t*p,size_t n){(void)p;return n;}static void sample(int16_t l,int16_t r){(void)l;(void)r;}static void poll(void){}static int16_t input(unsigned p,unsigned d,unsigned i,unsigned k){(void)p;(void)d;(void)i;(void)k;return 0;}
#define LOAD(name, ret, ...) ret (*name)(__VA_ARGS__) = (ret(*)(__VA_ARGS__))dlsym(lib,#name); assert(name)
static void run(const char* so,const char* rom){
 void* lib=dlopen(so,RTLD_NOW|RTLD_LOCAL); if(!lib){fprintf(stderr,"%s\n",dlerror());abort();}
 LOAD(retro_set_environment,void,retro_environment_t);LOAD(retro_set_video_refresh,void,retro_video_refresh_t);LOAD(retro_set_audio_sample,void,retro_audio_sample_t);LOAD(retro_set_audio_sample_batch,void,retro_audio_sample_batch_t);LOAD(retro_set_input_poll,void,retro_input_poll_t);LOAD(retro_set_input_state,void,retro_input_state_t);LOAD(retro_init,void,void);LOAD(retro_deinit,void,void);LOAD(retro_load_game,bool,const struct retro_game_info*);LOAD(retro_unload_game,void,void);LOAD(retro_run,void,void);LOAD(retro_reset,void,void);
 kind=(unsigned(*)(void))dlsym(lib,"retro_gbads_companion_kind");assert(kind);
 fno=0;enabled=presented=1;upd=0;
 retro_set_environment(env);retro_set_video_refresh(video);retro_set_audio_sample(sample);retro_set_audio_sample_batch(audio);retro_set_input_poll(poll);retro_set_input_state(input);retro_init();struct retro_game_info info={.path=rom};assert(retro_load_game(&info));
 for(fno=0;fno<N;fno++){if(fno==170)retro_reset();if(mode){if(fno==25)presented=0;if(fno==35)presented=1;if(fno==40||fno==50){enabled=fno==50;upd=1;}}retro_run();}
 retro_unload_game();retro_deinit();dlclose(lib);
}
int main(int argc,char**argv){assert(argc==7);dir=argv[5];wide=atoi(argv[6]); mode=0;run(argv[1],argv[4]);mode=2;run(argv[2],argv[4]);assert(split_count==0);restores=menu_count=unplug_count=disabled_count=0;mode=1;run(argv[3],argv[4]);printf("wide=%d split=%u hud_changes=%u menu=%u view_absence=%u option_disabled=%u restored=%u\n",wide,split_count,changes,menu_count,unplug_count,disabled_count,restores);assert(split_count>50&&changes>30&&menu_count>20&&unplug_count==10&&disabled_count==10&&restores>40);return 0;}
