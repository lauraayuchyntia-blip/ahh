// Audio: IDirectSound/IDirectSoundBuffer software mixer + BASS music subset (libopenmpt when HB_OPENMPT)
#include "com.h"
#include <pthread.h>
#include <math.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#define OUT_RATE 44100
static pthread_mutex_t mx=PTHREAD_MUTEX_INITIALIZER;
typedef struct{int used;u32 data;u32 bytes;int ch,bits,rate;double pos;int playing,loop;int vol;int pan;int freq;int primary;int refs;}Buf;
static Buf bufs[1024];
static int buf_of(u32 o){return OBJ_USER(o);}
extern const char* g_root;
// ---------- IDirectSound
static u32 ds_ret0(void){return 0;}
static u32 ds_addref(void){u32 o=THIS;ST32(o+4,LD32(o+4)+1);return LD32(o+4);}
static u32 ds_release(void){u32 o=THIS;u32 r=LD32(o+4)-1;ST32(o+4,r);return r;}
static u32 ds_qi(void){return 0x80004002;}
static const ComM BUFM[];
static int new_buf(void){for(int i=1;i<1024;i++)if(!bufs[i].used){memset(&bufs[i],0,sizeof(Buf));bufs[i].used=1;return i;}return 0;}
static u32 ds_createbuf(void){u32 d=ARG(1),pp=ARG(2);u32 fl=LD32(d+4);int i=new_buf();if(!i)return 0x8007000e;Buf*b=&bufs[i];b->vol=0;b->freq=0;b->refs=1;
 if(fl&1){b->primary=1;ST32(pp,com_new("IDirectSoundBuffer",BUFM,21,i,0));return 0;}
 u32 wf=LD32(d+16);b->bytes=LD32(d+8);b->ch=LD16(wf+2);b->rate=LD32(wf+4);b->bits=LD16(wf+14);b->data=gh_alloc(b->bytes?b->bytes:4,1);
 if(g_trace)fprintf(stderr,"[DS buf %d bytes=%u ch=%d rate=%d bits=%d flags=%x]\n",i,b->bytes,b->ch,b->rate,b->bits,fl);
 ST32(pp,com_new("IDirectSoundBuffer",BUFM,21,i,0));return 0;}
static u32 ds_dup(void){int s=buf_of(ARG(1));int i=new_buf();if(!i)return 0x8007000e;pthread_mutex_lock(&mx);Buf*b=&bufs[i];*b=bufs[s];b->playing=0;b->pos=0;b->refs=1;pthread_mutex_unlock(&mx);ST32(ARG(2),com_new("IDirectSoundBuffer",BUFM,21,i,0));return 0;}
static u32 ds_getcaps(void){u32 c=ARG(1);memset(M+c,0,LD32(c)?LD32(c):96);ST32(c,96);ST32(c+4,0x1f0|0x1);return 0;}
static const ComM DSM[]={{"QueryInterface",3,ds_qi},{"AddRef",1,ds_addref},{"Release",1,ds_release},{"CreateSoundBuffer",4,ds_createbuf},{"GetCaps",2,ds_getcaps},{"DuplicateSoundBuffer",3,ds_dup},
 {"SetCooperativeLevel",3,ds_ret0},{"Compact",1,ds_ret0},{"GetSpeakerConfig",2,ds_ret0},{"SetSpeakerConfig",2,ds_ret0},{"Initialize",2,ds_ret0}};
API(DSOUND,ord0,3){ST32(ARG(1),com_new("IDirectSound",DSM,11,0,0));return 0;}
// ---------- IDirectSoundBuffer
static u32 b_release(void){u32 o=THIS;u32 r=LD32(o+4)-1;ST32(o+4,r);if(r==0){int i=buf_of(o);pthread_mutex_lock(&mx);bufs[i].used=0;bufs[i].playing=0;pthread_mutex_unlock(&mx);}return r;}
static u32 b_getcaps(void){u32 c=ARG(1);memset(M+c,0,20);ST32(c,20);ST32(c+8,bufs[buf_of(THIS)].bytes);return 0;}
static u32 b_getpos(void){Buf*b=&bufs[buf_of(THIS)];u32 p=(u32)b->pos;if(b->ch&&b->bits){u32 al=b->ch*b->bits/8;p-=p%al;}if(ARG(1))ST32(ARG(1),p);if(ARG(2))ST32(ARG(2),p);return 0;}
static u32 b_getformat(void){return 0;}
static u32 b_getvol(void){if(ARG(1))ST32(ARG(1),bufs[buf_of(THIS)].vol);return 0;}
static u32 b_getpan(void){if(ARG(1))ST32(ARG(1),bufs[buf_of(THIS)].pan);return 0;}
static u32 b_getfreq(void){Buf*b=&bufs[buf_of(THIS)];if(ARG(1))ST32(ARG(1),b->freq?b->freq:b->rate);return 0;}
static u32 b_getstatus(void){Buf*b=&bufs[buf_of(THIS)];ST32(ARG(1),b->playing?(1|(b->loop?4:0)):0);return 0;}
static u32 b_lock(void){Buf*b=&bufs[buf_of(THIS)];u32 off=ARG(1),n=ARG(2),flags=ARG(7);if(flags&2){off=0;n=b->bytes;}if(off>b->bytes)return 0x80070057;if(off+n>b->bytes)n=b->bytes-off;
 u32 first=n;u32 rem=0;ST32(ARG(3),b->data+off);ST32(ARG(4),first);if(ARG(5))ST32(ARG(5),0);if(ARG(6))ST32(ARG(6),rem);return 0;}
static u32 b_play(void){Buf*b=&bufs[buf_of(THIS)];pthread_mutex_lock(&mx);if(!b->primary){b->playing=1;b->loop=ARG(3)&1;}pthread_mutex_unlock(&mx);return 0;}
static u32 b_setcur(void){Buf*b=&bufs[buf_of(THIS)];pthread_mutex_lock(&mx);b->pos=ARG(1);pthread_mutex_unlock(&mx);return 0;}
static u32 b_setvol(void){bufs[buf_of(THIS)].vol=(int)ARG(1);return 0;}
static u32 b_setpan(void){bufs[buf_of(THIS)].pan=(int)ARG(1);return 0;}
static u32 b_setfreq(void){bufs[buf_of(THIS)].freq=(int)ARG(1);return 0;}
static u32 b_stop(void){Buf*b=&bufs[buf_of(THIS)];pthread_mutex_lock(&mx);b->playing=0;pthread_mutex_unlock(&mx);return 0;}
static const ComM BUFM[]={{"QueryInterface",3,ds_qi},{"AddRef",1,ds_addref},{"Release",1,b_release},{"GetCaps",2,b_getcaps},{"GetCurrentPosition",3,b_getpos},{"GetFormat",5,b_getformat},
 {"GetVolume",2,b_getvol},{"GetPan",2,b_getpan},{"GetFrequency",2,b_getfreq},{"GetStatus",2,b_getstatus},{"Initialize",3,ds_ret0},{"Lock",8,b_lock},{"Play",4,b_play},{"SetCurrentPosition",2,b_setcur},
 {"SetFormat",2,ds_ret0},{"SetVolume",2,b_setvol},{"SetPan",2,b_setpan},{"SetFrequency",2,b_setfreq},{"Stop",1,b_stop},{"Unlock",5,ds_ret0},{"Restore",1,ds_ret0}};
// ---------- music (BASS subset)
#ifdef HB_OPENMPT
#include <libopenmpt/libopenmpt.h>
static openmpt_module* mod; static int mus_play,mus_vol=100;
#endif
static u8* mus_data;static size_t mus_len;
API(BASS,BASS_MusicLoad,6){ // mem,file,offset(lo),(hi),length,flags -> handle
 extern void conv_path(const char*,char*);const char*f=(const char*)(M+ARG(1));char p[1100];conv_path(f,p);
 if(g_trace)fprintf(stderr,"[BASS_MusicLoad %s]\n",p);
 if(ARG(0)){return 0;}
 int fd=open(p,O_RDONLY);if(fd<0){// case-insensitive fallback for last component
  return 0;}
 struct stat st;fstat(fd,&st);free(mus_data);mus_data=malloc(st.st_size);mus_len=read(fd,mus_data,st.st_size);close(fd);
#ifdef HB_OPENMPT
 int err=0;if(mod)openmpt_module_destroy(mod);mod=openmpt_module_create_from_memory2(mus_data,mus_len,0,0,0,0,&err,0,0);
 if(!mod){fprintf(stderr,"[openmpt load failed %d]\n",err);return 0;}
 openmpt_module_set_repeat_count(mod,-1);
#endif
 return 1;}
API(BASS,BASS_MusicPlayEx,4){
#ifdef HB_OPENMPT
 pthread_mutex_lock(&mx);if(mod){u32 pos=ARG(1);if(pos!=0xffffffffu)openmpt_module_set_position_order_row(mod,pos&0xffff,pos>>16);mus_play=1;}pthread_mutex_unlock(&mx);
#endif
 return 1;}
API(BASS,BASS_ChannelStop,1){
#ifdef HB_OPENMPT
 pthread_mutex_lock(&mx);mus_play=0;pthread_mutex_unlock(&mx);
#endif
 return 1;}
API(BASS,BASS_ChannelSetAttributes,4){
#ifdef HB_OPENMPT
 int v=(int)ARG(2);if(v>=0&&v<=100)mus_vol=v;
#endif
 return 1;}
// ---------- mixer
void audio_mix(short*out,int frames){
 static float acc[4096*2];if(frames>4096)frames=4096;memset(acc,0,sizeof(float)*2*frames);
 pthread_mutex_lock(&mx);
 for(int i=1;i<1024;i++){Buf*b=&bufs[i];if(!b->used||!b->playing||b->primary||!b->bytes)continue;
  int fs=b->ch*b->bits/8;if(fs<=0)continue;double step=(double)(b->freq?b->freq:b->rate)/OUT_RATE;
  float g=powf(10.f,(b->vol<-10000?-10000:b->vol>0?0:b->vol)/2000.f);float gl=g,gr=g;if(b->pan>0)gl*=powf(10.f,-b->pan/2000.f);else if(b->pan<0)gr*=powf(10.f,b->pan/2000.f);
  const u8*d=M+b->data;u32 nfr=b->bytes/fs;
  for(int k=0;k<frames;k++){u32 f0=(u32)b->pos;if(f0>=nfr){if(b->loop){b->pos-=nfr;f0=(u32)b->pos;}else{b->playing=0;b->pos=0;break;}}
   u32 f1=f0+1;if(f1>=nfr)f1=b->loop?0:f0;float fr=(float)(b->pos-f0);float l0,r0,l1,r1;
   #define SAMP(f,c) (b->bits==16?((short*)(d+(f)*fs))[(c)]/32768.f:((d[(f)*fs+(c)]-128)/128.f))
   int c2=b->ch>1?1:0;l0=SAMP(f0,0);r0=SAMP(f0,c2);l1=SAMP(f1,0);r1=SAMP(f1,c2);
   acc[2*k]+=(l0+(l1-l0)*fr)*gl;acc[2*k+1]+=(r0+(r1-r0)*fr)*gr;b->pos+=step;}}
#ifdef HB_OPENMPT
 if(mod&&mus_play){static short mb[4096*2];int n=openmpt_module_read_interleaved_stereo(mod,OUT_RATE,frames,mb);float g=mus_vol/100.f*0.8f;for(int k=0;k<n*2;k++)acc[k]+=mb[k]/32768.f*g;}
#endif
 pthread_mutex_unlock(&mx);
 for(int k=0;k<frames*2;k++){float v=acc[k];if(v>1)v=1;if(v<-1)v=-1;out[k]=(short)(v*32767);}}
// desktop test sink: HB_AUDIO_WAV=path writes mixed audio of the run
#ifndef __ANDROID__
static FILE*wavf;static pthread_t wt;static volatile int wrun;
static void*wav_thread(void*a){short buf[1024*2];while(wrun){audio_mix(buf,1024);fwrite(buf,4,1024,wavf);usleep(1024*1000000/OUT_RATE);}return 0;}
void audio_start(void){const char*p=getenv("HB_AUDIO_WAV");if(!p)return;wavf=fopen(p,"wb");u8 h[44]={0};fwrite(h,1,44,wavf);wrun=1;pthread_create(&wt,0,wav_thread,0);}
void audio_stop(void){if(!wavf)return;wrun=0;pthread_join(wt,0);long n=ftell(wavf)-44;u8 h[44];memcpy(h,"RIFF",4);*(u32*)(h+4)=n+36;memcpy(h+8,"WAVEfmt ",8);*(u32*)(h+16)=16;*(u16*)(h+20)=1;*(u16*)(h+22)=2;*(u32*)(h+24)=OUT_RATE;*(u32*)(h+28)=OUT_RATE*4;*(u16*)(h+32)=4;*(u16*)(h+34)=16;memcpy(h+36,"data",4);*(u32*)(h+40)=n;fseek(wavf,0,SEEK_SET);fwrite(h,1,44,wavf);fclose(wavf);}
#endif
