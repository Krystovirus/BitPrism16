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
static const char* dir; static const char* mode;static int hot, eligible, fno, errors, changes, frames=160, swap;
static struct retro_video_view views[2];static unsigned numViews;static unsigned prevW;
static bool update;
static unsigned expectedWidth(void) {return eligible && strcmp(mode,"disabled")!=0 ? 568:480;}
static void logger(enum retro_log_level l,const char* s,...) { (void)l; va_list a; va_start(a,s);vfprintf(stderr,s,a);va_end(a); }
static bool env(unsigned cmd,void* data){
 switch(cmd){
 case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback*)data)->log=logger;return true;
 case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
 case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char**)data=dir;return true;
 case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: return *(enum retro_pixel_format*)data==RETRO_PIXEL_FORMAT_XRGB8888;
 case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned*)data=2;return true;
 case RETRO_ENVIRONMENT_GET_VARIABLE:{struct retro_variable* v=data;v->value=NULL;if(!strcmp(v->key,"gbads_background_captures"))v->value="disabled";else if(!strcmp(v->key,"gbads_second_screen"))v->value="enabled";else if(!strcmp(v->key,"gbads_views"))v->value="enabled";else if(!strcmp(v->key,"gbads_map_refresh"))v->value="60";else if(!strcmp(v->key,"gbads_screens"))v->value=swap?"game_bottom":"game_top";else if(!strcmp(v->key,"gbads_bios"))v->value="disabled";else if(!strcmp(v->key,"gbads_solar_level"))v->value="5";else if(!strcmp(v->key,"gbads_wide_view"))v->value=mode;return !!v->value;}
 case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool*)data=update;update=false;return true;
 case RETRO_ENVIRONMENT_GET_VIDEO_VIEWS_STATUS: *(unsigned*)data=RETRO_VIDEO_VIEWS_STATUS_PRESENTS;return true;
 case RETRO_ENVIRONMENT_SET_VIDEO_VIEWS:{const struct retro_video_views* v=data;numViews=v->num_views;if(numViews==2)memcpy(views,v->views,sizeof(views));return true;}
 case RETRO_ENVIRONMENT_GET_EXECUTION_PHASE: if(data)*(enum retro_execution_phase*)data=RETRO_EXECUTION_PHASE_RETAINED;return true;
 case RETRO_ENVIRONMENT_SET_GEOMETRY:{const struct retro_game_geometry* g=data;fprintf(stderr,"geometry %ux%u max=%ux%u at frame %d\n",g->base_width,g->base_height,g->max_width,g->max_height,fno);++changes;if(g->base_width!=expectedWidth()||g->base_height!=640||g->max_width!=568||g->max_height!=640)++errors;return true;}
 case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2: case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS: return true;
 default: return false;
 }}
static void video(const void* ptr,unsigned w,unsigned h,size_t pitch){
 const unsigned e=expectedWidth();unsigned gamei=swap?1:0, secondi=swap?0:1;const struct retro_video_view* g=&views[gamei],*s=&views[secondi];
 if(!ptr||w!=e||h!=640||pitch<4*w||numViews!=2||g->width!=e||g->x!=0||g->height!=320||g->y!=320*gamei||s->width!=480||s->x!=(w-480)/2||s->height!=320||s->y!=320*secondi){fprintf(stderr,"BAD frame %d w=%u expected=%u views=%u offsets %u,%u %u,%u\n",fno,w,e,numViews,g->x,g->y,s->x,s->y);++errors;return;}
 const uint8_t* src=ptr;
 for(unsigned y=0;y<320;y++)for(unsigned x=0;x<s->x;x++){uint32_t a,b;memcpy(&a,src+(y+s->y)*pitch+x*4,4);memcpy(&b,src+(y+s->y)*pitch+(w-1-x)*4,4);if(a||b)++errors;}
 if(w!=prevW||fno==20||fno==60||fno==100||fno==140||fno==160){
  fprintf(stderr,"frame %d mode=%s packed=%ux%u pitch=%zu main=%u,%u,%u,%u sub=%u,%u,%u,%u\n",fno,mode,w,h,pitch,g->x,g->y,g->width,g->height,s->x,s->y,s->width,s->height);
  prevW=w;
 }
 if(fno==20||fno==60||fno==100||fno==140||fno==160){
  char name[1024];snprintf(name,sizeof(name),"%s/frame-%d.xrgb",dir,fno); FILE* f=fopen(name,"wb");if(!f){++errors;return;}
  for(unsigned y=0;y<320;y+=2)for(unsigned x=0;x<w;x+=2)fwrite(src+(y+g->y)*pitch+4*x,4,1,f);
  fclose(f);
  snprintf(name,sizeof(name),"%s/sub-%d.xrgb",dir,fno); f=fopen(name,"wb");if(!f){++errors;return;}
  for(unsigned y=0;y<320;y++)fwrite(src+(y+s->y)*pitch+4*s->x,4,480,f);
  fclose(f);
 }
}
static size_t audio(const int16_t* p,size_t n){(void)p;return n;}
static void sample(int16_t l,int16_t r){(void)l;(void)r;}
static void poll(void){}
static int16_t input(unsigned p,unsigned d,unsigned i,unsigned k){(void)p;(void)d;(void)i;(void)k;return 0;}
#define LOAD(name, ret, ...) ret (*name)(__VA_ARGS__) = (ret(*)(__VA_ARGS__))dlsym(lib,#name); if(!name){fprintf(stderr,"missing %s: %s\n",#name,dlerror());return 2;}
int main(int argc,char**argv){
 if(argc<7){fprintf(stderr,"usage: %s /abs/libgbaduo_core.so /abs/test.gba /abs/testdir mode eligible hot [swap]\n",argv[0]);return 2;}
 dir=argv[3]; mkdir(dir,0777); mode=argv[4];eligible=atoi(argv[5]);hot=atoi(argv[6]);if(argc>7)swap=atoi(argv[7]);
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
 LOAD(retro_get_system_av_info,void,struct retro_system_av_info*);
 retro_set_environment(env);retro_set_video_refresh(video);retro_set_audio_sample(sample);retro_set_audio_sample_batch(audio);retro_set_input_poll(poll);retro_set_input_state(input);retro_init();
 struct retro_game_info game={.path=argv[2]};if(!retro_load_game(&game)){fprintf(stderr,"load failed\n");return 2;}
 struct retro_system_av_info av;retro_get_system_av_info(&av);if(av.geometry.base_width!=expectedWidth()||av.geometry.max_width!=568||av.geometry.base_height!=640)++errors;
 for(fno=1;fno<=frames;fno++){if(hot && (fno==40||fno==120)){mode="16:9";update=true;}if(hot && fno==80){mode="disabled";update=true;}retro_run();}
 retro_unload_game();retro_deinit();if(hot&&eligible&&changes!=3)++errors;
 fprintf(stderr,"PASS? errors=%d geometry changes=%d frames=%d\n",errors,changes,frames);return errors?3:0;
}
