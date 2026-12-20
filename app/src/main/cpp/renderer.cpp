#include "renderer.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_NO_STDIO
#include "stb_image.h"
#include <cmath>
#include <cstring>
#include <algorithm>

namespace hb {

// ---------------- tiny matrix helpers (column-major) ----------------
struct M4 { float m[16]; };
static M4 mIdent(){ M4 r; memset(r.m,0,64); r.m[0]=r.m[5]=r.m[10]=r.m[15]=1; return r; }
static M4 mMul(const M4& a,const M4& b){ M4 r; for(int c=0;c<4;c++)for(int rr=0;rr<4;rr++){ float s=0; for(int k=0;k<4;k++) s+=a.m[k*4+rr]*b.m[c*4+k]; r.m[c*4+rr]=s; } return r; }
static M4 mPersp(float fovy,float asp,float n,float f){ M4 r; memset(r.m,0,64); float t=1.f/std::tan(fovy*0.5f);
    r.m[0]=t/asp; r.m[5]=t; r.m[10]=(f+n)/(n-f); r.m[11]=-1; r.m[14]=2*f*n/(n-f); return r; }
static M4 mLook(V3 e,V3 c,V3 up){ V3 f=norm(c-e), s=norm(cross(f,up)), u=cross(s,f); M4 r=mIdent();
    r.m[0]=s.x;r.m[4]=s.y;r.m[8]=s.z; r.m[1]=u.x;r.m[5]=u.y;r.m[9]=u.z; r.m[2]=-f.x;r.m[6]=-f.y;r.m[10]=-f.z;
    r.m[12]=-dot(s,e); r.m[13]=-dot(u,e); r.m[14]=dot(f,e); return r; }

static GLuint compile(GLenum t,const char* src){
    GLuint s=glCreateShader(t); glShaderSource(s,1,&src,nullptr); glCompileShader(s);
    GLint ok=0; glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
    if(!ok){ char b[1024]; glGetShaderInfoLog(s,1024,nullptr,b); fprintf(stderr,"shader error: %s\n",b); }
    return s;
}
static GLuint link(const char* vs,const char* fs){
    GLuint p=glCreateProgram(); GLuint a=compile(GL_VERTEX_SHADER,vs), b=compile(GL_FRAGMENT_SHADER,fs);
    glAttachShader(p,a); glAttachShader(p,b); glLinkProgram(p);
    GLint ok=0; glGetProgramiv(p,GL_LINK_STATUS,&ok);
    if(!ok){ char buf[1024]; glGetProgramInfoLog(p,1024,nullptr,buf); fprintf(stderr,"link error: %s\n",buf); }
    glDeleteShader(a); glDeleteShader(b); return p;
}

static const char* VS_LEVEL=R"(#version 300 es
layout(location=0) in vec3 aPos; layout(location=1) in vec3 aN; layout(location=2) in vec2 aUV;
uniform mat4 uVP; uniform mat4 uModel; uniform mat4 uView;
out vec2 vUV; out vec3 vN; out vec3 vW; out vec3 vVN;
void main(){
  vec4 w=uModel*vec4(aPos,1.0);
  vW=w.xyz; vN=mat3(uModel)*aN; vVN=mat3(uView)*vN; vUV=aUV;
  gl_Position=uVP*w;
})";
static const char* FS_LEVEL=R"(#version 300 es
precision highp float;
in vec2 vUV; in vec3 vN; in vec3 vW; in vec3 vVN;
uniform sampler2D uTex; uniform vec3 uCam; uniform vec4 uTint; uniform int uMode; // 0 level 1 ball body 2 glass
out vec4 o;
void main(){
  vec3 n=normalize(vN); vec3 v=normalize(uCam-vW);
  if(uMode==0 && dot(n,v)<0.0) n=-n;
  vec3 L=normalize(vec3(0.35,0.9,0.25));
  float d=max(dot(n,L),0.0);
  float light=0.50+0.62*d;
  if(uMode==2){
    vec2 uv=normalize(vVN).xy*0.5+0.5; uv.y=1.0-uv.y;
    vec4 t=texture(uTex,uv);
    o=vec4(t.rgb*1.05, t.a*0.85*uTint.a); return;
  }
  vec4 t=texture(uTex,vUV,0.0);
  if(uMode==0 && t.a<0.5) discard;
  vec3 col=t.rgb*uTint.rgb*light;
  o=vec4(col,1.0);
})";

static const char* VS_UI=R"(#version 300 es
layout(location=0) in vec2 aPos; layout(location=1) in vec2 aUV; layout(location=2) in vec4 aCol;
uniform vec2 uScr; out vec2 vUV; out vec4 vCol;
void main(){ vUV=aUV; vCol=aCol; gl_Position=vec4(aPos.x/uScr.x*2.0-1.0, 1.0-aPos.y/uScr.y*2.0, 0.0,1.0); })";
static const char* FS_UI=R"(#version 300 es
precision mediump float; in vec2 vUV; in vec4 vCol; uniform sampler2D uTex; out vec4 o;
void main(){ o=texture(uTex,vUV)*vCol; })";

GLuint Renderer::makeTex(const unsigned char* px,int w,int h,bool mip,bool nearest,bool repeat){
    GLuint t; glGenTextures(1,&t); glBindTexture(GL_TEXTURE_2D,t);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,px);
    bool pot=((w&(w-1))==0)&&((h&(h-1))==0);
    if(mip){ glGenerateMipmap(GL_TEXTURE_2D); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR); }
    else glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,nearest?GL_NEAREST:GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,(nearest||w<=4)?GL_NEAREST:GL_LINEAR);
    GLenum wr=repeat?GL_REPEAT:GL_CLAMP_TO_EDGE; (void)pot;
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,wr); glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,wr);
    return t;
}
GLuint Renderer::decodeTex(const std::vector<uint8_t>& d,bool repeat){
    int w,h,c; unsigned char* px=stbi_load_from_memory(d.data(),(int)d.size(),&w,&h,&c,4);
    if(!px) return white;
    bool tiny=false;
    GLuint t=makeTex(px,w,h,true,tiny,repeat); stbi_image_free(px); return t;
}
GLuint Renderer::loadTex(Game& g,const std::string& name){
    std::string key=name; for(auto&c:key) c=(char)tolower(c);
    auto it=texCache.find(key); if(it!=texCache.end()) return it->second;
    std::vector<uint8_t> d; GLuint t=white;
    if(g.pak.get("tex/"+key,d)) t=decodeTex(d,true);
    texCache[key]=t; return t;
}

void Renderer::buildBall(){
    const int SEG=36,RING=18; std::vector<float> v; std::vector<uint16_t> ix;
    for(int i=0;i<=RING;i++){ float a=(float)i/RING*3.14159265f; float y=std::cos(a), r=std::sin(a);
        for(int j=0;j<=SEG;j++){ float b=(float)j/SEG*6.2831853f; float x=r*std::cos(b), z=r*std::sin(b);
            v.insert(v.end(),{x,y,z,x,y,z,(float)j/SEG,(float)i/RING}); } }
    for(int i=0;i<RING;i++) for(int j=0;j<SEG;j++){ uint16_t a=i*(SEG+1)+j, b=a+SEG+1; ix.insert(ix.end(),{a,b,(uint16_t)(a+1),(uint16_t)(a+1),b,(uint16_t)(b+1)}); }
    ballIdx=(int)ix.size();
    glGenVertexArrays(1,&ballVao); glBindVertexArray(ballVao);
    glGenBuffers(1,&ballVbo); glBindBuffer(GL_ARRAY_BUFFER,ballVbo); glBufferData(GL_ARRAY_BUFFER,v.size()*4,v.data(),GL_STATIC_DRAW);
    glGenBuffers(1,&ballEbo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ballEbo); glBufferData(GL_ELEMENT_ARRAY_BUFFER,ix.size()*2,ix.data(),GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,32,(void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,32,(void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,32,(void*)24);
    glBindVertexArray(0);
}

bool Renderer::init(Game& g){
    progLevel=link(VS_LEVEL,FS_LEVEL); progUi=link(VS_UI,FS_UI);
    uVP=glGetUniformLocation(progLevel,"uVP"); uModel=glGetUniformLocation(progLevel,"uModel"); uView=glGetUniformLocation(progLevel,"uView");
    uCam=glGetUniformLocation(progLevel,"uCam"); uTint=glGetUniformLocation(progLevel,"uTint"); uTex=glGetUniformLocation(progLevel,"uTex"); uMode=glGetUniformLocation(progLevel,"uMode");
    uiScr=glGetUniformLocation(progUi,"uScr"); uiTex=glGetUniformLocation(progUi,"uTex");
    unsigned char wp[4]={255,255,255,255}; white=makeTex(wp,1,1,false,true,true);
    for(int p=0;p<2;p++){ std::vector<uint8_t> d; if(g.pak.get("font/sg28_"+std::to_string(p)+".png",d)){
        int w,h,c; unsigned char* px=stbi_load_from_memory(d.data(),(int)d.size(),&w,&h,&c,4);
        if(px){ fontTex[p]=makeTex(px,w,h,false,false,false); stbi_image_free(px);} else fontTex[p]=white; } else fontTex[p]=white; }
    std::vector<uint8_t> d;
    if(g.pak.get("tex/hamsterball.png",d)){ int w,h,c; unsigned char* px=stbi_load_from_memory(d.data(),(int)d.size(),&w,&h,&c,4); if(px){ ballTex=makeTex(px,w,h,true,false,false); stbi_image_free(px);} }
    if(!ballTex) ballTex=white;
    furTex=loadTex(g,"hamster.jpg");
    buildBall();
    glGenVertexArrays(1,&uiVao); glBindVertexArray(uiVao); glGenBuffers(1,&uiVbo); glBindBuffer(GL_ARRAY_BUFFER,uiVbo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,32,(void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,32,(void*)8);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,32,(void*)16);
    glBindVertexArray(0);
    return progLevel&&progUi;
}
void Renderer::shutdown(){ freeLevel(); for(auto&kv:texCache) if(kv.second!=white) glDeleteTextures(1,&kv.second); texCache.clear(); loadedIndex=-2; }

void Renderer::freeLevel(){
    if(vbo){ glDeleteBuffers(1,&vbo); vbo=0; } if(vao){ glDeleteVertexArrays(1,&vao); vao=0; }
    for(auto e:ebos) glDeleteBuffers(1,&e);
    ebos.clear(); draws.clear();
}
void Renderer::uploadLevel(Game& g){
    freeLevel();
    const Level& L=g.level;
    glGenVertexArrays(1,&vao); glBindVertexArray(vao);
    glGenBuffers(1,&vbo); glBindBuffer(GL_ARRAY_BUFFER,vbo); glBufferData(GL_ARRAY_BUFFER,L.verts.size()*4,L.verts.data(),GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,32,(void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,32,(void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,32,(void*)24);
    for(auto& gr:L.groups){
        GLuint e; glGenBuffers(1,&e); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,e);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,gr.idx.size()*4,gr.idx.data(),GL_STATIC_DRAW);
        ebos.push_back(e);
        draws.push_back({e,(int)gr.idx.size(), gr.tex.empty()?white:loadTex(g,gr.tex), false});
    }
    glBindVertexArray(0); loadedIndex=g.curIndex;
}

void Renderer::uiFlush(){
    if(uiVerts.empty()) return;
    glBindVertexArray(uiVao); glBindBuffer(GL_ARRAY_BUFFER,uiVbo);
    glBufferData(GL_ARRAY_BUFFER,uiVerts.size()*4,uiVerts.data(),GL_STREAM_DRAW);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,uiCur);
    glDrawArrays(GL_TRIANGLES,0,(GLsizei)(uiVerts.size()/8));
    uiVerts.clear();
}
void Renderer::uiQuad(GLuint tex,float x,float y,float w,float h,float u0,float v0,float u1,float v1,uint32_t col){
    if(tex!=uiCur){ uiFlush(); uiCur=tex; }
    float r=(col&255)/255.f,g=((col>>8)&255)/255.f,b=((col>>16)&255)/255.f,a=((col>>24)&255)/255.f;
    float q[6][8]={{x,y,u0,v0,r,g,b,a},{x+w,y,u1,v0,r,g,b,a},{x,y+h,u0,v1,r,g,b,a},
                   {x+w,y,u1,v0,r,g,b,a},{x+w,y+h,u1,v1,r,g,b,a},{x,y+h,u0,v1,r,g,b,a}};
    for(auto&v:q) uiVerts.insert(uiVerts.end(),v,v+8);
}

void Renderer::drawUi(Game& g){
    UiList ui; g.buildUi(ui);
    glDisable(GL_DEPTH_TEST); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(progUi); glUniform2f(uiScr,(float)W,(float)H); glUniform1i(uiTex,0);
    uiCur=white; uiVerts.clear();
    for(auto& c:ui.c){
        if(c.kind==0) uiQuad(white,c.x,c.y,c.w,c.h,0,0,1,1,c.col);
        else if(c.kind==2){ // ring: 40 thin segments
            const int N=40; float r=c.w; float th=std::max(3.f,r*0.05f);
            for(int i=0;i<N;i++){ float a0=(float)i/N*6.2831853f,a1=(float)(i+1)/N*6.2831853f;
                float x0=c.x+std::cos(a0)*r,y0=c.y+std::sin(a0)*r,x1=c.x+std::cos(a1)*r,y1=c.y+std::sin(a1)*r;
                float mx=(x0+x1)*0.5f,my=(y0+y1)*0.5f,l=std::sqrt((x1-x0)*(x1-x0)+(y1-y0)*(y1-y0));
                // axis-aligned approximation of a small square at segment centre (cheap, reads as a dotted ring)
                uiQuad(white,mx-th,my-th,th*2,th*2,0,0,1,1,c.col); (void)l; } }
        else if(c.kind==1){
            std::string txt=c.text; for(auto& ch:txt) ch=(char)toupper((unsigned char)ch);
            float s=c.w/g.font.lineH; float tw=g.font.width(txt)*s; float x=c.x;
            if(c.align==1) x-=tw*0.5f; else if(c.align==2) x-=tw;
            // shadow then text
            for(int pass=0;pass<2;pass++){
                float cx=x+(pass==0?2.f*(c.w/46.f)*0.5f:0.f), cy=c.y+(pass==0?2.f*(c.w/46.f)*0.5f:0.f);
                uint32_t col=pass==0?0xC0000000u:c.col;
                for(unsigned char ch:txt){ auto it=g.font.g.find(ch); if(it==g.font.g.end()){ cx+=12*s; continue; }
                    const Glyph& gl=it->second; GLuint tex=fontTex[gl.page&1];
                    uiQuad(tex,cx+gl.ox*s,cy+gl.oy*s,gl.w*s,gl.h*s,gl.x/256.f,gl.y/256.f,(gl.x+gl.w)/256.f,(gl.y+gl.h)/256.f,col);
                    cx+=gl.adv*s; }
            }
        }
    }
    uiFlush();
    glBindVertexArray(0);
}

void Renderer::render(Game& g){
    glViewport(0,0,W,H);
    bool inGame=g.state!=State::Menu;
    if(inGame&&loadedIndex!=g.curIndex) uploadLevel(g);
    bool dark=(g.curName=="LevelDark");
    if(inGame){ if(dark) glClearColor(0.05f,0.03f,0.12f,1); else glClearColor(0.45f,0.68f,0.95f,1); }
    else glClearColor(0.08f,0.12f,0.28f,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    if(inGame){
        glEnable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
        float asp=(float)W/(float)H;
        M4 P=mPersp(1.05f,asp,12.f,60000.f), Vw=mLook(g.camPos,g.camTarget,{0,1,0}); M4 VP=mMul(P,Vw);
        glUseProgram(progLevel);
        glUniformMatrix4fv(uVP,1,GL_FALSE,VP.m); glUniformMatrix4fv(uView,1,GL_FALSE,Vw.m);
        glUniform3f(uCam,g.camPos.x,g.camPos.y,g.camPos.z); glUniform1i(uTex,0);
        M4 I=mIdent(); glUniformMatrix4fv(uModel,1,GL_FALSE,I.m);
        glUniform4f(uTint,1,1,1,1); glUniform1i(uMode,0);
        glBindVertexArray(vao); glActiveTexture(GL_TEXTURE0);
        for(auto& d:draws){ glBindTexture(GL_TEXTURE_2D,d.tex); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,d.ebo); glDrawElements(GL_TRIANGLES,d.count,GL_UNSIGNED_INT,nullptr); }
        // ball
        auto model=[&](float scale){ M4 m=mIdent(); const float* r=g.rot;
            for(int i=0;i<3;i++)for(int j=0;j<3;j++) m.m[j*4+i]=r[i*3+j]*scale*g.R;
            m.m[12]=g.pos.x; m.m[13]=g.pos.y; m.m[14]=g.pos.z; return m; };
        glBindVertexArray(ballVao);
        M4 bm=model(0.80f); glUniformMatrix4fv(uModel,1,GL_FALSE,bm.m);
        glUniform1i(uMode,1); glUniform4f(uTint,1.0f,0.85f,0.6f,1); glBindTexture(GL_TEXTURE_2D,furTex);
        glDrawElements(GL_TRIANGLES,ballIdx,GL_UNSIGNED_SHORT,nullptr);
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE);
        M4 gm=model(1.0f); glUniformMatrix4fv(uModel,1,GL_FALSE,gm.m);
        glUniform1i(uMode,2); glUniform4f(uTint,1,1,1,1); glBindTexture(GL_TEXTURE_2D,ballTex);
        glDrawElements(GL_TRIANGLES,ballIdx,GL_UNSIGNED_SHORT,nullptr);
        glDepthMask(GL_TRUE); glBindVertexArray(0);
    }
    drawUi(g);
}

} // namespace hb
