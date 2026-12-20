#include "core.h"
#include <zlib.h>
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <sstream>

namespace hb {

// ===================== pak =====================
bool Pak::load(std::vector<uint8_t>&& data){
    blob=std::move(data);
    if(blob.size()<12||memcmp(blob.data(),"HBPK",4)) return false;
    uint32_t n,tsz; memcpy(&n,&blob[4],4); memcpy(&tsz,&blob[8],4);
    size_t p=12; base=12+tsz;
    for(uint32_t i=0;i<n;i++){
        uint16_t nl; memcpy(&nl,&blob[p],2); p+=2;
        std::string name((const char*)&blob[p],nl); p+=nl;
        E e; memcpy(&e.off,&blob[p],4); memcpy(&e.csz,&blob[p+4],4); memcpy(&e.rsz,&blob[p+8],4); p+=12;
        map[name]=e;
    }
    return true;
}
bool Pak::get(const std::string& name,std::vector<uint8_t>& out) const{
    auto it=map.find(name); if(it==map.end()) return false;
    const E& e=it->second; out.resize(e.rsz);
    uLongf dl=e.rsz;
    if(uncompress(out.data(),&dl,blob.data()+base+e.off,e.csz)!=Z_OK) return false;
    return dl==e.rsz;
}

// ===================== level =====================
bool Level::load(const std::vector<uint8_t>& d){
    if(d.size()<20||memcmp(d.data(),"HBL1",4)) return false;
    size_t p=4; uint32_t nv,nt,ng,nm;
    memcpy(&nv,&d[p],4); memcpy(&nt,&d[p+4],4); memcpy(&ng,&d[p+8],4); memcpy(&nm,&d[p+12],4); p+=16;
    std::vector<std::string> texs;
    for(uint32_t i=0;i<nt;i++){ uint8_t l=d[p++]; texs.emplace_back((const char*)&d[p],l); p+=l; }
    markers.clear();
    for(uint32_t i=0;i<nm;i++){ uint8_t l=d[p++]; Marker m; m.name.assign((const char*)&d[p],l); p+=l;
        float f[3]; memcpy(f,&d[p],12); p+=12; m.p={f[0],f[1],f[2]}; markers.push_back(m); }
    verts.resize((size_t)nv*8); memcpy(verts.data(),&d[p],(size_t)nv*32); p+=(size_t)nv*32;
    groups.clear();
    for(uint32_t i=0;i<ng;i++){
        int32_t ti; uint32_t ni; memcpy(&ti,&d[p],4); memcpy(&ni,&d[p+4],4); p+=8;
        Group g; if(ti>=0) g.tex=texs[ti];
        g.idx.resize(ni); memcpy(g.idx.data(),&d[p],(size_t)ni*4); p+=(size_t)ni*4;
        groups.push_back(std::move(g));
    }
    bmin={1e30f,1e30f,1e30f}; bmax={-1e30f,-1e30f,-1e30f};
    for(uint32_t i=0;i<nv;i++){ const float* v=&verts[i*8];
        bmin.x=std::min(bmin.x,v[0]); bmin.y=std::min(bmin.y,v[1]); bmin.z=std::min(bmin.z,v[2]);
        bmax.x=std::max(bmax.x,v[0]); bmax.y=std::max(bmax.y,v[1]); bmax.z=std::max(bmax.z,v[2]); }
    hasGoal=false; goalMin={1e30f,1e30f,1e30f}; goalMax={-1e30f,-1e30f,-1e30f};
    for(auto& g:groups){
        std::string t=g.tex; for(auto&c:t) c=(char)tolower(c);
        if(t.rfind("goal",0)!=0) continue;
        for(uint32_t ix:g.idx){ const float* v=&verts[(size_t)ix*8]; hasGoal=true;
            goalMin.x=std::min(goalMin.x,v[0]); goalMin.y=std::min(goalMin.y,v[1]); goalMin.z=std::min(goalMin.z,v[2]);
            goalMax.x=std::max(goalMax.x,v[0]); goalMax.y=std::max(goalMax.y,v[1]); goalMax.z=std::max(goalMax.z,v[2]); }
    }
    return true;
}

// ===================== font =====================
bool Font::load(const std::vector<uint8_t>& d){
    if(d.size()<8) return false;
    uint32_t pages,n; memcpy(&pages,&d[0],4); memcpy(&n,&d[4],4);
    for(uint32_t i=0;i<n;i++){
        size_t o=8+33*(size_t)i; if(o+33>d.size()) break;
        uint32_t code; memcpy(&code,&d[o],4);
        Glyph g; g.page=d[o+4]; float f[4]; memcpy(f,&d[o+5],16); g.x=f[0];g.y=f[1];g.w=f[2];g.h=f[3];
        int32_t k[3]; memcpy(k,&d[o+21],12); g.adv=k[0]; g.ox=k[1]; g.oy=k[2];
        this->g[(int)code]=g;
    }
    return !g.empty();
}
float Font::width(const std::string& s) const{
    float w=0; for(unsigned char c:s){ auto it=g.find(c); if(it!=g.end()) w+=it->second.adv; else w+=12; } return w;
}

// ===================== collision =====================
V3 closestPointOnTri(V3 p,const Tri& t){
    V3 a=t.a,b=t.b,c=t.c;
    V3 ab=b-a, ac=c-a, ap=p-a;
    float d1=dot(ab,ap), d2=dot(ac,ap);
    if(d1<=0&&d2<=0) return a;
    V3 bp=p-b; float d3=dot(ab,bp), d4=dot(ac,bp);
    if(d3>=0&&d4<=d3) return b;
    float vc=d1*d4-d3*d2;
    if(vc<=0&&d1>=0&&d3<=0){ float v=d1/(d1-d3); return a+ab*v; }
    V3 cp=p-c; float d5=dot(ab,cp), d6=dot(ac,cp);
    if(d6>=0&&d5<=d6) return c;
    float vb=d5*d2-d1*d6;
    if(vb<=0&&d2>=0&&d6<=0){ float w=d2/(d2-d6); return a+ac*w; }
    float va=d3*d6-d5*d4;
    if(va<=0&&(d4-d3)>=0&&(d5-d6)>=0){ float w=(d4-d3)/((d4-d3)+(d5-d6)); return b+(c-b)*w; }
    float denom=1.f/(va+vb+vc); float v=vb*denom, w=vc*denom;
    return a+ab*v+ac*w;
}

void World::build(const Level& L){
    tris.clear(); grid.clear();
    for(auto& g:L.groups){
        for(size_t i=0;i+2<g.idx.size();i+=3){
            const float* A=&L.verts[(size_t)g.idx[i]*8]; const float* B=&L.verts[(size_t)g.idx[i+1]*8]; const float* C=&L.verts[(size_t)g.idx[i+2]*8];
            Tri t; t.a={A[0],A[1],A[2]}; t.b={B[0],B[1],B[2]}; t.c={C[0],C[1],C[2]};
            V3 n=cross(t.b-t.a,t.c-t.a); float l=len(n); if(l<1e-3f) continue; t.n=n*(1.f/l);
            tris.push_back(t);
        }
    }
    for(size_t i=0;i<tris.size();i++){
        const Tri& t=tris[i];
        float mnx=std::min({t.a.x,t.b.x,t.c.x}),mxx=std::max({t.a.x,t.b.x,t.c.x});
        float mny=std::min({t.a.y,t.b.y,t.c.y}),mxy=std::max({t.a.y,t.b.y,t.c.y});
        float mnz=std::min({t.a.z,t.b.z,t.c.z}),mxz=std::max({t.a.z,t.b.z,t.c.z});
        int x0=(int)std::floor(mnx/cell),x1=(int)std::floor(mxx/cell);
        int y0=(int)std::floor(mny/cell),y1=(int)std::floor(mxy/cell);
        int z0=(int)std::floor(mnz/cell),z1=(int)std::floor(mxz/cell);
        for(int x=x0;x<=x1;x++) for(int y=y0;y<=y1;y++) for(int z=z0;z<=z1;z++) grid[key(x,y,z)].push_back((int)i);
    }
    stamp.assign(tris.size(),0); stampCur=0;
}
void World::query(V3 c,float r,std::vector<int>& out) const{
    out.clear(); ++stampCur;
    int x0=(int)std::floor((c.x-r)/cell),x1=(int)std::floor((c.x+r)/cell);
    int y0=(int)std::floor((c.y-r)/cell),y1=(int)std::floor((c.y+r)/cell);
    int z0=(int)std::floor((c.z-r)/cell),z1=(int)std::floor((c.z+r)/cell);
    for(int x=x0;x<=x1;x++) for(int y=y0;y<=y1;y++) for(int z=z0;z<=z1;z++){
        auto it=grid.find(key(x,y,z)); if(it==grid.end()) continue;
        for(int id:it->second){ if(stamp[id]==stampCur) continue; stamp[id]=stampCur; out.push_back(id); }
    }
}

// ===================== game =====================
// Calibrated from a trace of the original game (Wine, Level1):
//  - effective gravity along slopes ~900 u/s^2 (v^2 = 2 g h on a 47u drop: 60->290 u/s)
//  - half-offset mouse (160px of 320) -> ~45 u/s terminal => full input ~90 u/s
//  - coasting deceleration ~22 u/s^2 (constant), wall restitution ~0.3
static const float GRAV=900.f;
static const float ACC_GROUND=220.f, ACC_AIR=60.f, VMAX_CTRL=90.f, VMAX=900.f, FRICTION=22.f;
static float angDiff(float a,float b){ float d=std::fmod(b-a+3.14159265f,6.2831853f); if(d<0) d+=6.2831853f; return d-3.14159265f; }

bool Game::init(std::vector<uint8_t>&& pakData){
    if(!pak.load(std::move(pakData))) return false;
    std::vector<uint8_t> fd; if(pak.get("font/sg28.desc",fd)) font.load(fd);
    std::vector<uint8_t> lv;
    if(pak.get("levels.txt",lv)){
        std::string s(lv.begin(),lv.end()); std::istringstream is(s); std::string line;
        while(std::getline(is,line)){ size_t b=line.find('|'); if(b==std::string::npos) continue;
            levelList.push_back({line.substr(0,b),line.substr(b+1)}); }
    }
    state=State::Menu; return !levelList.empty();
}

static std::string up(std::string s){ for(auto&c:s) c=(char)toupper((unsigned char)c); return s; }
V3 Game::startPos(){
    const Marker* m=nullptr;
    for(auto& k:level.markers) if(up(k.name)=="START1-1"){ m=&k; break; }
    if(!m) for(auto& k:level.markers){ std::string n=up(k.name); if(n.rfind("START",0)==0 && n.find("DEBUG")==std::string::npos && n.find("START2")==std::string::npos){ m=&k; break; } }
    if(m) return m->p+V3{0,R+1,0};
    return {(level.bmin.x+level.bmax.x)*0.5f, level.bmax.y+100, (level.bmin.z+level.bmax.z)*0.5f};
}

bool Game::startLevel(int index){
    if(index<0||index>=(int)levelList.size()) return false;
    std::vector<uint8_t> d; if(!pak.get("levels/"+levelList[index].first+".hbl",d)) return false;
    if(!level.load(d)) return false;
    world.build(level); curIndex=index; curName=levelList[index].first;
    pos=startPos(); vel={0,0,0}; lastSafe=pos; grounded=false; airTime=0;
    for(int i=0;i<9;i++) rot[i]=(i%4==0)?1.f:0.f;
    if(level.hasGoal){ V3 g=(level.goalMin+level.goalMax)*0.5f; camYaw=std::atan2(g.x-pos.x,-(g.z-pos.z)); }
    else camYaw=0;
    playTime=0; state=State::Countdown; stateTime=0; nTouch=0; inX=inY=0;
    updateCamera(0,true);
    return true;
}

void Game::respawn(){
    const Marker* best=nullptr; float bd=1e30f;
    for(auto& m:level.markers){
        if(up(m.name).rfind("SAFESPOT",0)!=0) continue;
        V3 d=m.p-lastSafe; float dd=dot(d,d);
        if(dd<bd){ bd=dd; best=&m; }
    }
    pos=best? best->p+V3{0,R+10,0} : startPos();
    vel={0,0,0}; airTime=0; lastSafe=pos;
    events.push_back({EV_FALL,0});
}

void Game::step(float dt){
    // --- controls -> acceleration
    float f_x,f_z; forwardVec(f_x,f_z);
    V3 f{f_x,0,f_z}, r{-f_z,0,f_x};
    V3 wish=r*inX+f*inY; float wl=len(wish); if(wl>1.f){ wish=wish*(1.f/wl); wl=1.f; }
    float acc=grounded?ACC_GROUND:ACC_AIR;
    V3 hv{vel.x,0,vel.z};
    if(wl>0.02f){
        V3 w=norm(wish); float target=VMAX_CTRL*wl; float along=dot(hv,w);
        if(along<target){ float dv=std::min(acc*dt,target-along); vel=vel+w*dv; }
        else if(grounded){ /* faster than input target: coast (friction below) */ }
        if(grounded){ float hs=len(hv); if(hs>target){ float nhs=std::max(target,hs-FRICTION*dt); float k=nhs/hs; vel.x*=k; vel.z*=k; } }
    } else if(grounded){
        float hs=len(hv); if(hs>0){ float nhs=std::max(0.f,hs-FRICTION*dt); float k=nhs/hs; vel.x*=k; vel.z*=k; }
    }
    vel.y-=GRAV*dt;
    float sp=len(vel); if(sp>VMAX) vel=vel*(VMAX/sp);
    pos=pos+vel*dt;
    // --- collisions
    bool ground=false; float worstImpact=0;
    for(int it=0;it<4;it++){
        world.query(pos,R+4.f,qbuf);
        bool any=false;
        for(int id:qbuf){
            const Tri& t=world.tris[id];
            V3 cp=closestPointOnTri(pos,t); V3 d=pos-cp; float dist=len(d);
            if(dist>=R) continue;
            V3 n;
            if(dist>1e-4f) n=d*(1.f/dist);
            else { n=t.n; if(dot(n,vel)>0) n=n*-1.f; }
            pos=pos+n*(R-dist); any=true;
            float vn=dot(vel,n);
            if(vn<0){
                worstImpact=std::min(worstImpact,vn);
                float e=(vn<-120.f)?0.30f:0.f;
                vel=vel-n*((1.f+e)*vn);
            }
            if(n.y>0.55f) ground=true;
        }
        if(!any) break;
    }
    grounded=ground;
    if(ground){ airTime=0; lastSafe=pos; } else airTime+=dt;
    if(worstImpact<-120.f && stateTime-lastBump>0.12f){ lastBump=stateTime; events.push_back({EV_BUMP,std::min(1.f,-worstImpact/500.f)}); }
    // --- visual rotation
    V3 hv2{vel.x,0,vel.z}; float hs=len(hv2);
    if(grounded&&hs>1.f){
        V3 axis=norm(cross(V3{0,1,0},hv2)); float ang=hs*dt/R;
        float c=std::cos(ang), s=std::sin(ang), t=1-c; float x=axis.x,y=axis.y,z=axis.z;
        float Rm[9]={t*x*x+c,t*x*y-s*z,t*x*z+s*y, t*x*y+s*z,t*y*y+c,t*y*z-s*x, t*x*z-s*y,t*y*z+s*x,t*z*z+c};
        float o[9]; for(int i=0;i<3;i++)for(int j=0;j<3;j++){ o[i*3+j]=Rm[i*3]*rot[j]+Rm[i*3+1]*rot[3+j]+Rm[i*3+2]*rot[6+j]; }
        memcpy(rot,o,sizeof o);
    }
    rollSpeed=grounded?hs:0;
}

void Game::updateCamera(float dt,bool snap){
    float cosP=std::cos(camPitch), sinP=std::sin(camPitch);
    float fx,fz; forwardVec(fx,fz);
    V3 dir{fx*cosP,-sinP,fz*cosP};
    V3 ideal=pos-dir*camDist; camTarget=pos+V3{0,25,0};
    if(snap) camPos=ideal; else { float k=1.f-std::exp(-dt*7.f); camPos=camPos+(ideal-camPos)*k; }
}

void Game::update(float dt){
    if(dt>0.1f) dt=0.1f;
    stateTime+=dt;
    // control axes
    if(controlMode==CM_TILT){ inX=std::max(-1.f,std::min(1.f,tiltX)); inY=std::max(-1.f,std::min(1.f,tiltY)); }
    else {
        inX=inY=0; float R0=0.16f*screenH;
        for(int i=0;i<nTouch;i++){ auto& t=touches[i]; if(t.role==0) continue;
            float dx=(t.x-t.x0)/R0, dy=-(t.y-t.y0)/R0; float l=std::sqrt(dx*dx+dy*dy); if(l>1){dx/=l;dy/=l;}
            inX=dx; inY=dy; break; }
    }
    if(state==State::Countdown){
        int before=(int)std::floor(stateTime-dt); int now=(int)std::floor(stateTime);
        if(now!=before && now<3) events.push_back({EV_COUNT,(float)(3-now)});
        if(stateTime==dt) events.push_back({EV_COUNT,3});
        updateCamera(dt,false);
        if(stateTime>=3.f){ state=State::Play; stateTime=0; events.push_back({EV_GO,0}); }
        return;
    }
    if(state==State::Play){
        playTime+=dt;
        // fixed substeps
        int n=std::max(1,(int)std::ceil(dt/(1.f/240.f))); n=std::min(n,24); float h=dt/n;
        for(int i=0;i<n;i++) step(h);
        // camera yaw follows heading
        float hs=std::sqrt(vel.x*vel.x+vel.z*vel.z);
        if(hs>140.f){ float target=std::atan2(vel.x,-vel.z); camYaw+=angDiff(camYaw,target)*std::min(1.f,dt*(1.2f+hs/900.f)); }
        updateCamera(dt,false);
        // fall
        if(airTime>1.25f || pos.y<level.bmin.y-300.f) respawn();
        // goal
        if(level.hasGoal){
            if(pos.x>level.goalMin.x-40&&pos.x<level.goalMax.x+40&&pos.z>level.goalMin.z-40&&pos.z<level.goalMax.z+40&&
               pos.y>level.goalMin.y-70&&pos.y<level.goalMax.y+150){
                state=State::Win; stateTime=0; events.push_back({EV_GOAL,0});
                auto it=best.find(curName); if(it==best.end()||playTime<it->second){ best[curName]=playTime; bestDirty=true; }
            }
        }
    } else if(state==State::Win||state==State::Pause){
        if(state==State::Win){ updateCamera(dt,false); }
    }
}

// ===================== input / ui =====================
void Game::onButton(int id){
    events.push_back({EV_CLICK,0});
    if(id>=100&&id<100+(int)levelList.size()){ startLevel(id-100); return; }
    switch(id){
        case 1: if(state==State::Play||state==State::Countdown){ prevState=state; state=State::Pause; } break;
        case 2: if(state==State::Pause){ state=prevState; } break;
        case 3: startLevel(curIndex); break;
        case 4: state=State::Menu; break;
        case 5: if(curIndex+1<(int)levelList.size()) startLevel(curIndex+1); else state=State::Menu; break;
        case 6: controlMode=(controlMode+1)%3; break;
    }
}
void Game::touchDown(int id,float x,float y){
    for(auto& b:btns) if(x>=b.x&&x<=b.x+b.w&&y>=b.y&&y<=b.y+b.h){ onButton(b.id); return; }
    if((state==State::Play||state==State::Countdown)&&controlMode!=CM_TILT&&nTouch<8){
        bool ok=(controlMode==CM_DRAG)||x<screenW*0.6f;
        if(ok){ touches[nTouch++]={id,x,y,x,y,controlMode==CM_DRAG?2:1}; }
    }
}
void Game::touchMove(int id,float x,float y){ for(int i=0;i<nTouch;i++) if(touches[i].id==id){ touches[i].x=x; touches[i].y=y; } }
void Game::touchUp(int id,float,float){
    for(int i=0;i<nTouch;i++) if(touches[i].id==id){ touches[i]=touches[--nTouch]; break; }
}

void Game::addBtn(UiList& ui,float x,float y,float w,float h,const std::string& label,int id,uint32_t col){
    ui.rect(x,y,w,h,col); ui.rect(x+3,y+3,w-6,h-6,(col&0x00FFFFFFu)|0x60000000u);
    float sz=std::min(h*0.62f,w/ std::max(1.f,(float)label.size()*0.55f)); 
    ui.text(x+w*0.5f,y+(h-sz)*0.5f,sz,label,0xFFFFFFFFu,1);
    btns.push_back({x,y,w,h,id});
}
static std::string fmtTime(float t){ int m=(int)(t/60); float s=t-m*60; char b[32]; snprintf(b,sizeof b,"%d:%05.2f",m,s); return b; }

void Game::buildUi(UiList& ui){
    btns.clear();
    float W=(float)screenW,H=(float)screenH,u=H/720.f;
    const char* modeName[3]={"CONTROL: JOYSTICK","CONTROL: TILT","CONTROL: DRAG"};
    if(state==State::Menu){
        ui.rect(0,0,W,H,rgba(20,30,70,255)); ui.rect(0,0,W,H*0.28f,rgba(40,60,130,255));
        ui.text(W*0.5f,16*u,92*u,"HAMSTERBALL",rgba(255,220,80),1);
        ui.text(W*0.5f,100*u,32*u,"GOLD  -  ANDROID PORT",rgba(200,220,255),1);
        int n=(int)levelList.size(); int cols=5; float bw=190*u,bh=96*u,gx=24*u,gy=22*u;
        float totalW=cols*bw+(cols-1)*gx; float x0=(W-totalW)*0.5f, y0=170*u;
        for(int i=0;i<n;i++){
            int cx=i%cols, cy=i/cols; float x=x0+cx*(bw+gx), y=y0+cy*(bh+gy);
            addBtn(ui,x,y,bw,bh,levelList[i].second,100+i,rgba(200,110,30,230));
            auto it=best.find(levelList[i].first);
            if(it!=best.end()) ui.text(x+bw*0.5f,y+bh-30*u,24*u,fmtTime(it->second),rgba(255,255,160),1);
        }
        addBtn(ui,(W-420*u)*0.5f,H-96*u,420*u,70*u,modeName[controlMode],6,rgba(40,140,200,230));
        return;
    }
    // HUD
    if(state==State::Play||state==State::Countdown||state==State::Pause){
        ui.text(24*u,14*u,48*u,fmtTime(playTime),rgba(255,255,255));
        auto it=best.find(curName); if(it!=best.end()) ui.text(24*u,64*u,26*u,"BEST "+fmtTime(it->second),rgba(255,240,150));
        addBtn(ui,W-110*u,14*u,92*u,70*u,"II",1,rgba(30,30,30,200));
    }
    if(state==State::Countdown){
        int c=3-(int)stateTime; if(c<1) c=1;
        ui.text(W*0.5f,H*0.28f,160*u,std::to_string(c),rgba(255,230,90),1);
    }
    if((state==State::Play&&stateTime<0.8f)) ui.text(W*0.5f,H*0.28f,140*u,"GO!",rgba(120,255,120),1);
    if((state==State::Play||state==State::Countdown)&&controlMode!=CM_TILT){
        for(int i=0;i<nTouch;i++){ auto& t=touches[i]; float R0=0.16f*H;
            ui.ring(t.x0,t.y0,R0,rgba(255,255,255,90));
            float dx=t.x-t.x0,dy=t.y-t.y0; float l=std::sqrt(dx*dx+dy*dy); if(l>R0){dx*=R0/l;dy*=R0/l;}
            ui.ring(t.x0+dx,t.y0+dy,R0*0.38f,rgba(255,200,60,200)); }
    }
    if(state==State::Pause){
        ui.rect(0,0,W,H,rgba(0,0,0,150));
        ui.text(W*0.5f,70*u,90*u,"PAUSED",rgba(255,255,255),1);
        addBtn(ui,(W-380*u)*0.5f,210*u,380*u,84*u,"RESUME",2,rgba(60,170,60,230));
        addBtn(ui,(W-380*u)*0.5f,312*u,380*u,84*u,"RETRY",3,rgba(200,140,30,230));
        addBtn(ui,(W-380*u)*0.5f,414*u,380*u,84*u,"LEVEL SELECT",4,rgba(170,60,60,230));
        addBtn(ui,(W-520*u)*0.5f,516*u,520*u,70*u,modeName[controlMode],6,rgba(40,140,200,230));
    }
    if(state==State::Win){
        ui.rect(0,0,W,H,rgba(0,0,0,120));
        ui.text(W*0.5f,80*u,100*u,"FINISH!",rgba(255,230,90),1);
        ui.text(W*0.5f,200*u,64*u,fmtTime(playTime),rgba(255,255,255),1);
        auto it=best.find(curName); if(it!=best.end()) ui.text(W*0.5f,280*u,34*u,"BEST "+fmtTime(it->second),rgba(255,240,150),1);
        addBtn(ui,(W-380*u)*0.5f,350*u,380*u,84*u,"NEXT LEVEL",5,rgba(60,170,60,230));
        addBtn(ui,(W-380*u)*0.5f,450*u,380*u,84*u,"RETRY",3,rgba(200,140,30,230));
        addBtn(ui,(W-380*u)*0.5f,550*u,380*u,84*u,"LEVEL SELECT",4,rgba(170,60,60,230));
    }
}

std::string Game::bestToString() const{
    std::string s; for(auto& kv:best){ char b[96]; snprintf(b,sizeof b,"%s=%.3f\n",kv.first.c_str(),kv.second); s+=b; } return s;
}
void Game::loadBest(const std::string& s){
    std::istringstream is(s); std::string line;
    while(std::getline(is,line)){ size_t e=line.find('='); if(e==std::string::npos) continue; best[line.substr(0,e)]=(float)atof(line.c_str()+e+1); }
}

} // namespace hb
