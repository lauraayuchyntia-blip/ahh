#include <android/log.h>
#include <android/asset_manager.h>
#include <android/sensor.h>
#include <android_native_app_glue.h>
#include <EGL/egl.h>
#include <jni.h>
#include <cstdio>
#include <cmath>
#include <ctime>
#include <string>
#include <vector>
#include "core/core.h"
#include "renderer.h"
#include "audio.h"
#define LOG(...) __android_log_print(ANDROID_LOG_INFO,"hamsterball",__VA_ARGS__)
using namespace hb;

struct App {
    android_app* a=nullptr;
    EGLDisplay dpy=EGL_NO_DISPLAY; EGLSurface surf=EGL_NO_SURFACE; EGLContext ctx=EGL_NO_CONTEXT;
    Game game; Renderer rend; Audio audio;
    bool gameInit=false, glReady=false, focused=false, paused=true;
    ASensorManager* sm=nullptr; const ASensor* acc=nullptr; ASensorEventQueue* q=nullptr;
    float ax=0,ay=0,calX=0,calY=0; bool needCal=true; State lastState=State::Menu;
    timespec last{};
    std::string bestPath;
} A;

static void immersive(android_app* app){
    JavaVM* vm=app->activity->vm; JNIEnv* env; vm->AttachCurrentThread(&env,nullptr);
    jobject act=app->activity->clazz;
    jclass c=env->GetObjectClass(act);
    jmethodID gw=env->GetMethodID(c,"getWindow","()Landroid/view/Window;");
    jobject w=env->CallObjectMethod(act,gw);
    jclass wc=env->GetObjectClass(w);
    jmethodID gd=env->GetMethodID(wc,"getDecorView","()Landroid/view/View;");
    jobject dv=env->CallObjectMethod(w,gd);
    jclass vc=env->GetObjectClass(dv);
    jmethodID sf=env->GetMethodID(vc,"setSystemUiVisibility","(I)V");
    env->CallVoidMethod(dv,sf,0x1706);
    if(env->ExceptionCheck()) env->ExceptionClear();
    vm->DetachCurrentThread();
}
static bool loadAsset(android_app* app,const char* n,std::vector<uint8_t>& out){
    AAsset* as=AAssetManager_open(app->activity->assetManager,n,AASSET_MODE_BUFFER); if(!as) return false;
    off_t len=AAsset_getLength(as); out.resize(len); AAsset_read(as,out.data(),len); AAsset_close(as); return true;
}
static void saveBest(){
    FILE* f=fopen(A.bestPath.c_str(),"w"); if(!f) return; std::string s=A.game.bestToString(); fwrite(s.data(),1,s.size(),f); fclose(f); A.game.bestDirty=false;
}
static bool initEgl(){
    A.dpy=eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(A.dpy,nullptr,nullptr);
    const EGLint ca[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE};
    EGLConfig cfg; EGLint n=0; if(!eglChooseConfig(A.dpy,ca,&cfg,1,&n)||n<1){
        const EGLint cb[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RED_SIZE,5,EGL_GREEN_SIZE,6,EGL_BLUE_SIZE,5,EGL_DEPTH_SIZE,16,EGL_NONE};
        if(!eglChooseConfig(A.dpy,cb,&cfg,1,&n)||n<1) return false; }
    EGLint fmt; eglGetConfigAttrib(A.dpy,cfg,EGL_NATIVE_VISUAL_ID,&fmt);
    ANativeWindow_setBuffersGeometry(A.a->window,0,0,fmt);
    A.surf=eglCreateWindowSurface(A.dpy,cfg,A.a->window,nullptr);
    const EGLint xa[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    A.ctx=eglCreateContext(A.dpy,cfg,EGL_NO_CONTEXT,xa);
    if(A.surf==EGL_NO_SURFACE||A.ctx==EGL_NO_CONTEXT) return false;
    return eglMakeCurrent(A.dpy,A.surf,A.surf,A.ctx)==EGL_TRUE;
}
static void termEgl(){
    if(A.dpy!=EGL_NO_DISPLAY){
        eglMakeCurrent(A.dpy,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        if(A.ctx!=EGL_NO_CONTEXT) eglDestroyContext(A.dpy,A.ctx);
        if(A.surf!=EGL_NO_SURFACE) eglDestroySurface(A.dpy,A.surf);
        eglTerminate(A.dpy);
    }
    A.dpy=EGL_NO_DISPLAY; A.surf=EGL_NO_SURFACE; A.ctx=EGL_NO_CONTEXT; A.glReady=false;
}
static void sensors(bool on){
    if(!A.q) return;
    if(on){ ASensorEventQueue_enableSensor(A.q,A.acc); ASensorEventQueue_setEventRate(A.q,A.acc,16000); }
    else ASensorEventQueue_disableSensor(A.q,A.acc);
}
static int32_t onInput(android_app*,AInputEvent* e){
    if(AInputEvent_getType(e)==AINPUT_EVENT_TYPE_MOTION){
        int32_t act=AMotionEvent_getAction(e); int idx=(act&AMOTION_EVENT_ACTION_POINTER_INDEX_MASK)>>AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
        int a=act&AMOTION_EVENT_ACTION_MASK; int n=AMotionEvent_getPointerCount(e);
        if(a==AMOTION_EVENT_ACTION_DOWN||a==AMOTION_EVENT_ACTION_POINTER_DOWN)
            A.game.touchDown(AMotionEvent_getPointerId(e,idx),AMotionEvent_getX(e,idx),AMotionEvent_getY(e,idx));
        else if(a==AMOTION_EVENT_ACTION_UP||a==AMOTION_EVENT_ACTION_POINTER_UP||a==AMOTION_EVENT_ACTION_CANCEL)
            A.game.touchUp(AMotionEvent_getPointerId(e,idx),AMotionEvent_getX(e,idx),AMotionEvent_getY(e,idx));
        else if(a==AMOTION_EVENT_ACTION_MOVE)
            for(int i=0;i<n;i++) A.game.touchMove(AMotionEvent_getPointerId(e,i),AMotionEvent_getX(e,i),AMotionEvent_getY(e,i));
        return 1;
    }
    if(AInputEvent_getType(e)==AINPUT_EVENT_TYPE_KEY&&AKeyEvent_getKeyCode(e)==AKEYCODE_BACK){
        if(AKeyEvent_getAction(e)==AKEY_EVENT_ACTION_UP){ if(!A.game.back()) ANativeActivity_finish(A.a->activity); }
        return 1;
    }
    return 0;
}
static void onCmd(android_app* app,int32_t cmd){
    switch(cmd){
    case APP_CMD_INIT_WINDOW:
        if(app->window){
            if(initEgl()){
                if(!A.gameInit){
                    std::vector<uint8_t> pk; if(loadAsset(app,"hb.pak",pk)&&A.game.init(std::move(pk))){
                        A.gameInit=true;
                        FILE* f=fopen(A.bestPath.c_str(),"r"); if(f){ std::string s; char b[512]; size_t k; while((k=fread(b,1,sizeof b,f))>0) s.append(b,k); fclose(f); A.game.loadBest(s); }
                        A.audio.init(A.game.pak);
                    } else LOG("pak load failed");
                }
                if(A.gameInit) A.glReady=A.rend.init(A.game);
                immersive(app);
            }
        } break;
    case APP_CMD_TERM_WINDOW:
        if(A.glReady) A.rend.shutdown();
        termEgl(); break;
    case APP_CMD_GAINED_FOCUS: A.focused=true; A.paused=false; sensors(true); A.audio.pause(false); immersive(app); clock_gettime(CLOCK_MONOTONIC,&A.last); break;
    case APP_CMD_LOST_FOCUS: case APP_CMD_PAUSE:
        A.focused=false; A.paused=true; sensors(false); A.game.pauseIfPlaying(); A.audio.setRoll(0); A.audio.pause(true);
        if(A.gameInit&&A.game.bestDirty) saveBest(); break;
    case APP_CMD_DESTROY: A.audio.shutdown(); break;
    }
}
static void pollSensor(){
    if(!A.q) return; ASensorEvent ev;
    while(ASensorEventQueue_getEvents(A.q,&ev,1)>0) if(ev.type==ASENSOR_TYPE_ACCELEROMETER){ A.ax=ev.acceleration.x; A.ay=ev.acceleration.y; }
}
void android_main(android_app* app){
    A.a=app; app->onAppCmd=onCmd; app->onInputEvent=onInput;
    A.bestPath=std::string(app->activity->internalDataPath?app->activity->internalDataPath:"/data/local/tmp")+"/best.txt";
    A.sm=ASensorManager_getInstance(); A.acc=ASensorManager_getDefaultSensor(A.sm,ASENSOR_TYPE_ACCELEROMETER);
    if(A.acc) A.q=ASensorManager_createEventQueue(A.sm,app->looper,LOOPER_ID_USER,nullptr,nullptr);
    clock_gettime(CLOCK_MONOTONIC,&A.last);
    while(true){
        int ev; android_poll_source* src;
        while(ALooper_pollAll((A.glReady&&!A.paused)?0:-1,nullptr,&ev,(void**)&src)>=0){
            if(src) src->process(app,src);
            pollSensor();
            if(app->destroyRequested){ termEgl(); return; }
        }
        if(!A.glReady||A.paused) continue;
        timespec now; clock_gettime(CLOCK_MONOTONIC,&now);
        float dt=(now.tv_sec-A.last.tv_sec)+(now.tv_nsec-A.last.tv_nsec)*1e-9f; A.last=now; if(dt>0.05f) dt=0.05f;
        EGLint w,h; eglQuerySurface(A.dpy,A.surf,EGL_WIDTH,&w); eglQuerySurface(A.dpy,A.surf,EGL_HEIGHT,&h);
        A.game.resize(w,h); A.rend.resize(w,h);
        // tilt: calibrate at the start of each countdown (landscape ROTATION_90)
        if(A.game.state==State::Countdown&&A.lastState!=State::Countdown) A.needCal=true;
        A.lastState=A.game.state;
        if(A.needCal&&(A.ax!=0||A.ay!=0||true)){ A.calX=A.ax; A.calY=A.ay; A.needCal=false; }
        float tx=(A.ay-A.calY)/3.f, ty=-(A.ax-A.calX)/3.f;
        tx=fmaxf(-1,fminf(1,tx)); ty=fmaxf(-1,fminf(1,ty));
        A.game.setTilt(tx,ty);
        A.game.update(dt);
        for(auto& e:A.game.events) A.audio.play(e.type);
        A.game.events.clear();
        A.audio.setRoll((A.game.state==State::Play&&A.game.grounded)?fminf(1.f,A.game.rollSpeed/900.f):0.f);
        A.rend.render(A.game);
        eglSwapBuffers(A.dpy,A.surf);
        if(A.game.bestDirty) saveBest();
    }
}
