// Android platform: NativeActivity window/EGL, touch->mouse, OpenSL ES audio, asset extraction
#include "shim.h"
#include <jni.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <android/log.h>
#include <android/asset_manager.h>
#include <android/native_window.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#define LOG(...) __android_log_print(ANDROID_LOG_INFO,"hamsterball",__VA_ARGS__)
extern int g_mouse_x,g_mouse_y,g_mouse_btn,g_mouse_dx,g_mouse_dy; extern const char* g_root; extern int g_trace;
extern void gfx_present_to(int,int); extern void audio_mix(short*,int); extern int hb_run(const char*,const char*);
static struct android_app* app; static EGLDisplay dpy; static EGLSurface surf=EGL_NO_SURFACE; static EGLContext ctx=EGL_NO_CONTEXT; static EGLConfig cfg;
static int sw=640,sh=480;
// ---------- EGL
static void make_surface(void){ if(!app->window)return; surf=eglCreateWindowSurface(dpy,cfg,app->window,0); eglMakeCurrent(dpy,surf,surf,ctx); eglQuerySurface(dpy,surf,EGL_WIDTH,&sw); eglQuerySurface(dpy,surf,EGL_HEIGHT,&sh); eglSwapInterval(dpy,1); LOG("surface %dx%d",sw,sh);}
static void kill_surface(void){ if(surf!=EGL_NO_SURFACE){eglMakeCurrent(dpy,EGL_NO_SURFACE,EGL_NO_SURFACE,ctx);eglDestroySurface(dpy,surf);surf=EGL_NO_SURFACE;}}
// ---------- audio (OpenSL ES)
#define AF 1024
static SLObjectItf eng,mixo,pl; static SLAndroidSimpleBufferQueueItf bq; static short abuf[2][AF*2]; static int abi;
static void bq_cb(SLAndroidSimpleBufferQueueItf q,void*c){audio_mix(abuf[abi],AF);(*q)->Enqueue(q,abuf[abi],sizeof abuf[abi]);abi^=1;}
static void audio_init(void){ SLEngineItf e; if(slCreateEngine(&eng,0,0,0,0,0))return; (*eng)->Realize(eng,SL_BOOLEAN_FALSE); (*eng)->GetInterface(eng,SL_IID_ENGINE,&e);
 (*e)->CreateOutputMix(e,&mixo,0,0,0); (*mixo)->Realize(mixo,SL_BOOLEAN_FALSE);
 SLDataLocator_AndroidSimpleBufferQueue lq={SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE,2};
 SLDataFormat_PCM fm={SL_DATAFORMAT_PCM,2,SL_SAMPLINGRATE_44_1,SL_PCMSAMPLEFORMAT_FIXED_16,SL_PCMSAMPLEFORMAT_FIXED_16,SL_SPEAKER_FRONT_LEFT|SL_SPEAKER_FRONT_RIGHT,SL_BYTEORDER_LITTLEENDIAN};
 SLDataSource src={&lq,&fm}; SLDataLocator_OutputMix lo={SL_DATALOCATOR_OUTPUTMIX,mixo}; SLDataSink snk={&lo,0};
 const SLInterfaceID ids[1]={SL_IID_ANDROIDSIMPLEBUFFERQUEUE}; const SLboolean req[1]={SL_BOOLEAN_TRUE};
 if((*e)->CreateAudioPlayer(e,&pl,&src,&snk,1,ids,req))return; (*pl)->Realize(pl,SL_BOOLEAN_FALSE);
 SLPlayItf p; (*pl)->GetInterface(pl,SL_IID_PLAY,&p); (*pl)->GetInterface(pl,SL_IID_ANDROIDSIMPLEBUFFERQUEUE,&bq); (*bq)->RegisterCallback(bq,bq_cb,0);
 memset(abuf,0,sizeof abuf); (*bq)->Enqueue(bq,abuf[0],sizeof abuf[0]); (*bq)->Enqueue(bq,abuf[1],sizeof abuf[1]); abi=0; (*p)->SetPlayState(p,SL_PLAYSTATE_PLAYING);}
// ---------- threading model: android_main thread = looper/input/lifecycle; game thread (big stack) = guest + GL + audio
#include <pthread.h>
static pthread_mutex_t qm=PTHREAD_MUTEX_INITIALIZER;
typedef struct{int k;float x,y;}Ev; static Ev evq[256]; static int qh,qt;
static void push_ev(int k,float x,float y){pthread_mutex_lock(&qm);int n=(qt+1)&255;if(n!=qh){evq[qt].k=k;evq[qt].x=x;evq[qt].y=y;qt=n;}pthread_mutex_unlock(&qm);}
// ---------- input: touch drag = relative mouse, first touch point = absolute jump, 2nd finger / BACK = ESC
static int tid=-1; static float lx,ly; static float gain=1.3f;
static void fit(float*s,float*ox,float*oy){float sx=(float)sw/640,sy=(float)sh/480;*s=sx<sy?sx:sy;*ox=(sw-640**s)/2;*oy=(sh-480**s)/2;}
static void key(int vk){win_push_msg(0x100,vk,0);win_push_msg(0x101,vk,0);}
static void set_cursor(int x,int y,int dx,int dy){if(x<0)x=0;if(y<0)y=0;if(x>639)x=639;if(y>479)y=479;g_mouse_dx+=dx;g_mouse_dy+=dy;g_mouse_x=x;g_mouse_y=y;win_push_msg(0x200,g_mouse_btn?1:0,(y<<16)|(x&0xffff));}
static void btn(int b){if(b==g_mouse_btn)return;win_push_msg(b?0x201:0x202,b?1:0,(g_mouse_y<<16)|(g_mouse_x&0xffff));g_mouse_btn=b;}
static void drain_events(void){ // game thread
 for(;;){Ev e;pthread_mutex_lock(&qm);if(qh==qt){pthread_mutex_unlock(&qm);break;}e=evq[qh];qh=(qh+1)&255;pthread_mutex_unlock(&qm);
  float s,ox,oy;fit(&s,&ox,&oy);
  if(e.k==0){lx=e.x;ly=e.y;set_cursor((int)((lx-ox)/s),(int)((ly-oy)/s),0,0);btn(1);}
  else if(e.k==1){int dx=(int)((e.x-lx)/s*gain),dy=(int)((e.y-ly)/s*gain);if(dx||dy){set_cursor(g_mouse_x+dx,g_mouse_y+dy,dx,dy);lx=e.x;ly=e.y;}}
  else if(e.k==2){btn(0);}
  else if(e.k==3){key(0x1b);}}}
static int on_input(AInputEvent*ev){
 if(AInputEvent_getType(ev)==AINPUT_EVENT_TYPE_KEY){ int k=AKeyEvent_getKeyCode(ev),a=AKeyEvent_getAction(ev); if(k==AKEYCODE_BACK){if(a==AKEY_EVENT_ACTION_DOWN)push_ev(3,0,0);return 1;} return 0;}
 if(AInputEvent_getType(ev)!=AINPUT_EVENT_TYPE_MOTION)return 0;
 int act=AMotionEvent_getAction(ev),m=act&AMOTION_EVENT_ACTION_MASK;
 if(m==AMOTION_EVENT_ACTION_DOWN){tid=AMotionEvent_getPointerId(ev,0);push_ev(0,AMotionEvent_getX(ev,0),AMotionEvent_getY(ev,0));}
 else if(m==AMOTION_EVENT_ACTION_POINTER_DOWN){push_ev(3,0,0);}
 else if(m==AMOTION_EVENT_ACTION_MOVE){int n=AMotionEvent_getPointerCount(ev);for(int i=0;i<n;i++)if(AMotionEvent_getPointerId(ev,i)==tid)push_ev(1,AMotionEvent_getX(ev,i),AMotionEvent_getY(ev,i));}
 else if(m==AMOTION_EVENT_ACTION_UP||m==AMOTION_EVENT_ACTION_CANCEL){push_ev(2,0,0);tid=-1;}
 return 1;}
static volatile int win_gen,win_ack,win_lost; static volatile int paused;
static void on_cmd(struct android_app*a,int32_t c){
 switch(c){case APP_CMD_INIT_WINDOW:win_lost=0;win_gen++;break;
  case APP_CMD_TERM_WINDOW:{win_lost=1;int t=0;while(surf!=EGL_NO_SURFACE&&t<300){usleep(10000);t++;}break;}
  case APP_CMD_PAUSE:paused=1;break;case APP_CMD_RESUME:paused=0;break;case APP_CMD_DESTROY:_exit(0);break;}}
static int32_t on_input_cb(struct android_app*a,AInputEvent*e){return on_input(e);}
static void looper_loop(void){int ev;struct android_poll_source*src;
 for(;;){while(ALooper_pollAll(-1,0,&ev,(void**)&src)>=0){if(src)src->process(app,src);
   if(app->destroyRequested)_exit(0);}}}
// game thread side window management
static int my_gen=0;
static void sync_window(void){
 if(win_lost){ if(surf!=EGL_NO_SURFACE)kill_surface(); return; }
 if(surf==EGL_NO_SURFACE&&dpy&&app->window&&win_gen!=0){make_surface();my_gen=win_gen;}
}
static double now_ms(void);
void platform_gl_init(void){
 while(!app->window||win_gen==0)usleep(20000);
 dpy=eglGetDisplay(EGL_DEFAULT_DISPLAY);eglInitialize(dpy,0,0);
 EGLint ca[]={EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,0,EGL_NONE};EGLint n;eglChooseConfig(dpy,ca,&cfg,1,&n);
 EGLint xa[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};ctx=eglCreateContext(dpy,cfg,EGL_NO_CONTEXT,xa);make_surface();my_gen=win_gen;
 LOG("GL %s | %s",glGetString(GL_VERSION),glGetString(GL_RENDERER));audio_init();}
#include <time.h>
static double now_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000.0+t.tv_nsec/1e6;}
void platform_pump(void){static double last;double n=now_ms();if(n-last<3.0&&!paused&&!win_lost)return;last=n;
 sync_window();while(paused||win_lost||surf==EGL_NO_SURFACE){usleep(30000);sync_window();}
 drain_events();}
int hb_frame;
void platform_present(void){hb_frame++;if(surf==EGL_NO_SURFACE)return;gfx_present_to(sw,sh);eglSwapBuffers(dpy,surf);}
// ---------- assets: hb.pak = [u32 count] { u16 namelen, name, u32 size, data }...
static int extract(AAssetManager*am,const char*asset,const char*dir){
 AAsset*a=AAssetManager_open(am,asset,AASSET_MODE_STREAMING);if(!a){LOG("no asset %s",asset);return -1;}
 u32 cnt;AAsset_read(a,&cnt,4);static u8 buf[1<<16];char path[1200];
 for(u32 i=0;i<cnt;i++){u16 nl;char nm[600];AAsset_read(a,&nl,2);AAsset_read(a,nm,nl);nm[nl]=0;u32 sz;AAsset_read(a,&sz,4);
  snprintf(path,sizeof path,"%s/%s",dir,nm);for(char*p=path+strlen(dir)+1;*p;p++)if(*p=='/'){*p=0;mkdir(path,0755);*p='/';}
  int fd=open(path,O_WRONLY|O_CREAT|O_TRUNC,0644);u32 left=sz;while(left){int r=AAsset_read(a,buf,left<sizeof buf?left:sizeof buf);if(r<=0)break;if(fd>=0)write(fd,buf,r);left-=r;}if(fd>=0)close(fd);}
 AAsset_close(a);return 0;}
static int copy_asset(AAssetManager*am,const char*asset,const char*dst){AAsset*a=AAssetManager_open(am,asset,AASSET_MODE_STREAMING);if(!a)return -1;int fd=open(dst,O_WRONLY|O_CREAT|O_TRUNC,0644);static u8 b[1<<16];int r;while((r=AAsset_read(a,b,sizeof b))>0)write(fd,b,r);close(fd);AAsset_close(a);return 0;}
static void* game_thread(void*a){hb_run((const char*)a,".");_exit(0);return 0;}
void android_main(struct android_app*st){
 app=st;st->onAppCmd=on_cmd;st->onInputEvent=on_input_cb;
 const char*base=st->activity->internalDataPath;char game[1100],dump[1100],mark[1100];snprintf(game,sizeof game,"%s/game",base);snprintf(dump,sizeof dump,"%s/hb_init.bin",base);snprintf(mark,sizeof mark,"%s/game/.extracted_v1",base);
 mkdir(base,0755);mkdir(game,0755);
 if(access(mark,F_OK)){LOG("extracting game data");if(extract(st->activity->assetManager,"hb.pak",game)==0){int f=open(mark,O_WRONLY|O_CREAT,0644);if(f>=0)close(f);}}
 if(access(dump,F_OK))copy_asset(st->activity->assetManager,"hb_init.bin",dump);
 chdir(game);LOG("start game root=%s",game);
 static char gd[1100],gp[1100];strcpy(gd,".");strcpy(gp,dump);pthread_t th;pthread_attr_t at;pthread_attr_init(&at);pthread_attr_setstacksize(&at,256u<<20);
 pthread_create(&th,&at,game_thread,gp);
 looper_loop();}
