#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#include "third_party/miniaudio.h"
#include "audio.h"
#include <vector>
#include <string>
#include <atomic>
#include <cstring>
#include <cmath>
extern "C" int stb_vorbis_decode_memory(const unsigned char*,int,int*,int*,short**);

namespace hb {
namespace {
struct Clip { std::vector<float> s; };   // mono float @ 44100
struct Voice { const Clip* c=nullptr; size_t pos=0; float vol=1; };
const int RATE=44100;
Clip clips[8]; // 1 bump 2 fall 3 goal 4 count 5 go 6 click 7 roll
Voice voices[12];
std::atomic<float> rollVol{0};
size_t rollPos=0;
ma_device dev; bool up=false;

bool loadClip(const Pak& p,const char* name,Clip& out){
    std::vector<uint8_t> d; if(!p.get(std::string("snd/")+name,d)) return false;
    int ch=0,sr=0; short* pcm=nullptr;
    int n=stb_vorbis_decode_memory(d.data(),(int)d.size(),&ch,&sr,&pcm);
    if(n<=0||!pcm) return false;
    out.s.reserve((size_t)((double)n*RATE/sr)+1);
    for(double t=0;t<n-1;t+=(double)sr/RATE){
        int i=(int)t; float f=(float)(t-i); float a=0,b=0;
        for(int c=0;c<ch;c++){ a+=pcm[i*ch+c]; b+=pcm[(i+1)*ch+c]; }
        a/=ch*32768.f; b/=ch*32768.f; out.s.push_back(a+(b-a)*f);
    }
    free(pcm); return true;
}
void cb(ma_device*,void* out,const void*,ma_uint32 frames){
    float* o=(float*)out;
    float rv=rollVol.load();
    for(ma_uint32 i=0;i<frames;i++){
        float m=0;
        for(auto& v:voices) if(v.c){ m+=v.c->s[v.pos]*v.vol; if(++v.pos>=v.c->s.size()) v.c=nullptr; }
        if(rv>0.01f&&!clips[7].s.empty()){ m+=clips[7].s[rollPos]*rv*0.6f; if(++rollPos>=clips[7].s.size()) rollPos=0; }
        if(m>1)m=1; if(m<-1)m=-1;
        o[i*2]=o[i*2+1]=m;
    }
}
}
bool Audio::init(const Pak& p){
    const char* names[8]={0,"Collide.ogg","Zoopdown.ogg","Whistle.ogg","Bing.ogg","Bing.ogg","minipop.ogg","Roll.ogg"};
    for(int i=1;i<8;i++) loadClip(p,names[i],clips[i]);
    ma_device_config cfg=ma_device_config_init(ma_device_type_playback);
    cfg.playback.format=ma_format_f32; cfg.playback.channels=2; cfg.sampleRate=RATE;
    cfg.dataCallback=cb; cfg.periodSizeInMilliseconds=30;
    if(ma_device_init(nullptr,&cfg,&dev)!=MA_SUCCESS) return false;
    if(ma_device_start(&dev)!=MA_SUCCESS){ ma_device_uninit(&dev); return false; }
    up=true; return true;
}
void Audio::play(int ev){
    if(!up||ev<1||ev>6||clips[ev].s.empty()) return;
    float vol=(ev==EV_BUMP)?0.7f:1.f;
    for(auto& v:voices) if(!v.c){ v.pos=0; v.vol=vol; v.c=&clips[ev]; return; }
}
void Audio::setRoll(float v){ rollVol.store(v); }
void Audio::pause(bool p){ if(!up) return; if(p) ma_device_stop(&dev); else ma_device_start(&dev); }
void Audio::shutdown(){ if(up){ ma_device_uninit(&dev); up=false; } }
}
