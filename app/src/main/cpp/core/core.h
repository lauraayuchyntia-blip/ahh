// Hamsterball Android port - platform independent core (no GL, no Android).
#pragma once
#include <cstdint>
#include <cmath>
#include <string>
#include <vector>
#include <unordered_map>

namespace hb {

struct V3 { float x=0,y=0,z=0; };
inline V3 operator+(V3 a,V3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline V3 operator-(V3 a,V3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline V3 operator*(V3 a,float s){return {a.x*s,a.y*s,a.z*s};}
inline float dot(V3 a,V3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V3 cross(V3 a,V3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float len(V3 a){return std::sqrt(dot(a,a));}
inline V3 norm(V3 a){float l=len(a); return l>1e-9f? a*(1.f/l):V3{0,1,0};}

// ---- pak ----------------------------------------------------------------
struct Pak {
    std::vector<uint8_t> blob;
    struct E { uint32_t off, csz, rsz; };
    std::unordered_map<std::string,E> map;
    size_t base=0;
    bool load(std::vector<uint8_t>&& data);
    bool get(const std::string& name, std::vector<uint8_t>& out) const;
    bool has(const std::string& name) const { return map.count(name)>0; }
};

// ---- level ----------------------------------------------------------------
struct Group { std::string tex; std::vector<uint32_t> idx; };
struct Marker { std::string name; V3 p; };
struct Level {
    std::vector<float> verts;               // 8 floats per vertex: pos3 normal3 uv2
    std::vector<Group> groups;
    std::vector<Marker> markers;
    V3 bmin, bmax;
    bool hasGoal=false; V3 goalMin, goalMax;
    bool load(const std::vector<uint8_t>& d);
};

// ---- font -------------------------------------------------------------------
struct Glyph { int page; float x,y,w,h; int adv, ox, oy; };
struct Font {
    std::unordered_map<int,Glyph> g;
    float lineH=46;
    bool load(const std::vector<uint8_t>& d);
    float width(const std::string& s) const;
};

// ---- ui command list --------------------------------------------------------
struct UiCmd { int kind; float x,y,w,h; uint32_t col; std::string text; int align; }; // kind 0 rect 1 text 2 ring
struct UiList {
    std::vector<UiCmd> c;
    void rect(float x,float y,float w,float h,uint32_t col){ c.push_back({0,x,y,w,h,col,"",0}); }
    void text(float x,float y,float size,const std::string& s,uint32_t col,int align=0){ c.push_back({1,x,y,size,0,col,s,align}); }
    void ring(float cx,float cy,float r,uint32_t col){ c.push_back({2,cx,cy,r,0,col,"",0}); }
};
inline uint32_t rgba(int r,int g,int b,int a=255){ return (uint32_t)r|((uint32_t)g<<8)|((uint32_t)b<<16)|((uint32_t)a<<24); }

// ---- collision world -----------------------------------------------------
struct Tri { V3 a,b,c,n; };
struct World {
    std::vector<Tri> tris;
    float cell=160.f;
    std::unordered_map<uint64_t,std::vector<int>> grid;
    mutable std::vector<uint32_t> stamp; mutable uint32_t stampCur=0;
    static uint64_t key(int x,int y,int z){ return ((uint64_t)(x+4096)&0x1FFFFF)|(((uint64_t)(y+4096)&0x1FFFFF)<<21)|(((uint64_t)(z+4096)&0x1FFFFF)<<42); }
    void build(const Level& L);
    void query(V3 c,float r,std::vector<int>& out) const;
};
V3 closestPointOnTri(V3 p,const Tri& t);

// ---- game ----------------------------------------------------------------
enum class State { Menu, Countdown, Play, Win, Pause };
enum EventType { EV_BUMP=1, EV_FALL, EV_GOAL, EV_COUNT, EV_GO, EV_CLICK };
struct Event { int type; float a; };
enum ControlMode { CM_JOYSTICK=0, CM_TILT=1, CM_DRAG=2 };

struct Game {
    // data
    Pak pak; Font font;
    std::vector<std::pair<std::string,std::string>> levelList;
    Level level; World world;
    std::string curName; int curIndex=-1;
    // ball
    V3 pos, vel; float R=25.f; bool grounded=false; float rollSpeed=0, groundTime=0;
    V3 lastSafe; float airTime=0;
    float rot[9]={1,0,0,0,1,0,0,0,1};   // ball orientation (row-major 3x3)
    bool bestDirty=false;
    // camera
    float camYaw=0, camPitch=0.45f, camDist=330.f; V3 camPos, camTarget;
    // state
    State state=State::Menu; float stateTime=0, playTime=0, bestShown=0;
    std::unordered_map<std::string,float> best;
    int controlMode=CM_JOYSTICK;
    // input
    float inX=0,inY=0;             // movement axes (x right, y forward)
    float tiltX=0,tiltY=0;
    int screenW=1280, screenH=720;
    struct Touch{ int id; float x0,y0,x,y; int role; } touches[8]; int nTouch=0; // role 1=stick 2=drag
    std::vector<Event> events;
    float lastBump=0;
    int menuPage=0; State prevState=State::Play;

    bool init(std::vector<uint8_t>&& pakData);
    bool startLevel(int index);
    void update(float dt);
    void resize(int w,int h){ screenW=w; screenH=h; }
    void touchDown(int id,float x,float y);
    void touchMove(int id,float x,float y);
    void touchUp(int id,float x,float y);
    void buildUi(UiList& ui);
    void setTilt(float x,float y){ tiltX=x; tiltY=y; }
    void respawn();
    void pauseIfPlaying(){ if(state==State::Play||state==State::Countdown){ prevState=state; state=State::Pause; } }
    bool back(){ if(state==State::Play||state==State::Countdown){ pauseIfPlaying(); return true; } if(state==State::Pause||state==State::Win){ state=State::Menu; return true; } return false; }
    // helpers
    void forwardVec(float&fx,float&fz) const { fx=std::sin(camYaw); fz=-std::cos(camYaw); }
    std::string bestToString() const;
    void loadBest(const std::string& s);
  private:
    void step(float dt);
    void updateCamera(float dt, bool snap);
    struct Btn{ float x,y,w,h; int id; };
    std::vector<Btn> btns;
    void addBtn(UiList& ui,float x,float y,float w,float h,const std::string& label,int id,uint32_t col=0xD0804020u);
    void onButton(int id);
    V3 startPos(); 
    std::vector<int> qbuf;
};

} // namespace hb
