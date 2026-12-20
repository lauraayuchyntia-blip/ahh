#pragma once
#include "core/core.h"
#include <GLES3/gl3.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace hb {
class Renderer {
public:
    bool init(Game& g);          // call with a current GL context
    void shutdown();
    void render(Game& g);
    void resize(int w,int h){ W=w; H=h; }
private:
    int W=1280,H=720;
    // programs
    GLuint progLevel=0, progUi=0;
    GLint uVP=-1,uModel=-1,uCam=-1,uTint=-1,uTex=-1,uMode=-1,uView=-1;
    GLint uiScr=-1,uiTex=-1;
    // level gpu data
    struct DrawG{ GLuint ebo; int count; GLuint tex; bool blend; };
    GLuint vao=0,vbo=0; std::vector<DrawG> draws; std::vector<GLuint> ebos; int loadedIndex=-2;
    // ball
    GLuint ballVao=0,ballVbo=0,ballEbo=0; int ballIdx=0;
    // textures
    std::unordered_map<std::string,GLuint> texCache; GLuint white=0, fontTex[2]={0,0}, ballTex=0, furTex=0;
    GLuint loadTex(Game& g,const std::string& name);
    GLuint makeTex(const unsigned char* rgba,int w,int h,bool mip,bool nearest,bool repeat);
    GLuint decodeTex(const std::vector<uint8_t>& d,bool repeat);
    void uploadLevel(Game& g);
    void freeLevel();
    void buildBall();
    // ui
    GLuint uiVao=0,uiVbo=0; std::vector<float> uiVerts; GLuint uiCur=0;
    void uiFlush();
    void uiQuad(GLuint tex,float x,float y,float w,float h,float u0,float v0,float u1,float v1,uint32_t col);
    void drawUi(Game& g);
};
}
