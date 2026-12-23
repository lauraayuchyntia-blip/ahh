// GLES3 backend: emulates the D3D8 fixed-function pipeline (T&L, lights, texture stages, fog, blend)
#include "gfx.h"
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
extern int g_trace;
#define VW_ 640
#define VH_ 480
static int W_=VW_,H_=VH_;
// ---------- state
static float xf_world[16],xf_view[16],xf_proj[16],xf_tex[8][16];
static float mat[17]={1,1,1,1, 1,1,1,1, 0,0,0,0, 0,0,0,1, 0};
typedef struct{int on;u8 raw[104];}Light; static Light lights[8];
static u32 rs[256];
static u32 tss[8][40];
static int cur_tex[8];
static int vp_x,vp_y,vp_w=VW_,vp_h=VH_; static float vp_zmin=0,vp_zmax=1;
static GLuint prog,fbo,fbo_tex,fbo_rb;
static GLint U_W,U_V,U_P,U_NM,U_RHW,U_VP,U_LIGHTING,U_NL,U_MAT,U_AMB,U_SRC,U_TEX[4],U_TM[4],U_TF[4],U_LIGHT,U_FOG,U_TFACTOR,U_STG,U_SAMP[4],U_AREF,U_AFUNC,U_ATEST,U_SPEC,U_TCI[4],U_FOGCOL,U_FOGP,U_NORM;
static void ident(float*m){memset(m,0,64);m[0]=m[5]=m[10]=m[15]=1;}
typedef struct{GLuint id;int w,h,levels,fmt;u32 loaded;int used;}GT; static GT gtex[1024];static int ngt=1;
static const char* VS=
"#version 300 es\nprecision highp float;\n"
"layout(location=0) in vec4 aPos; layout(location=1) in vec3 aNrm; layout(location=2) in vec4 aCol; layout(location=3) in vec4 aSpc;\n"
"layout(location=4) in vec4 aT0; layout(location=5) in vec4 aT1; layout(location=6) in vec4 aT2; layout(location=7) in vec4 aT3;\n"
"uniform mat4 uW,uV,uP; uniform mat3 uNM; uniform int uRHW; uniform vec2 uVP;\n"
"uniform int uLighting,uNL,uNorm; uniform vec4 uMat[5]; uniform vec4 uAmb; uniform ivec4 uSrc;\n" // src: diffuse,ambient,specular,emissive (0 material,1 col1,2 col2)
"uniform vec4 uLight[8*6]; uniform int uSpec;\n"
"uniform mat4 uTM[4]; uniform ivec4 uTF; uniform ivec4 uTCI0; uniform vec4 uFog; uniform ivec2 uFogMode;\n"
"out vec4 vCol; out vec4 vSpc; out vec2 vT0,vT1,vT2,vT3; out float vFog;\n"
"vec2 tc(int s, vec4 raw, vec3 eyeP, vec3 eyeN){ int idx=uTCI0[s]; vec4 c=raw; int mode=idx>>16;\n"
" if(mode==1) c=vec4(eyeN,1.0); else if(mode==2) c=vec4(eyeP,1.0); else if(mode==3) c=vec4(reflect(normalize(eyeP),normalize(eyeN)),1.0);\n"
" int f=uTF[s]; if(f!=0){ vec4 r=uTM[s]*vec4(c.xy,(mode!=0)?c.z:0.0,1.0); if(mode!=0) r=uTM[s]*vec4(c.xyz,1.0); return ((f&256)!=0)? r.xy/ (abs(r.z)<1e-6?1e-6:r.z):r.xy; } return c.xy; }\n"
"void main(){\n"
" vec4 col=aCol; vec4 spc=aSpc; vec3 eyeP; vec3 eyeN=normalize(uNM*aNrm);\n"
" if(uRHW!=0){ float w=1.0/aPos.w; vec2 n=vec2(aPos.x/uVP.x*2.0-1.0, 1.0-aPos.y/uVP.y*2.0); gl_Position=vec4(n*w,(aPos.z*2.0-1.0)*w,w); eyeP=vec3(0.0); vFog=spc.a; }\n"
" else { vec4 wp=uW*vec4(aPos.xyz,1.0); vec4 ep=uV*wp; eyeP=ep.xyz; vec4 cp=uP*ep; gl_Position=vec4(cp.x,cp.y,cp.z*2.0-cp.w,cp.w);\n"
"  float z=abs(ep.z); if(uFogMode.x==1) vFog=clamp((uFog.y-z)/(uFog.y-uFog.x),0.0,1.0); else if(uFogMode.x==2) vFog=clamp(exp(-uFog.z*z),0.0,1.0); else if(uFogMode.x==3) vFog=clamp(exp(-uFog.z*uFog.z*z*z),0.0,1.0); else vFog=1.0; }\n"
" if(uLighting!=0 && uRHW==0){\n"
"  vec4 mD=uMat[0],mA=uMat[1],mS=uMat[2],mE=uMat[3]; float pw=uMat[4].x;\n"
"  vec4 cD=(uSrc.x==1)?aCol:((uSrc.x==2)?aSpc:mD); vec4 cA=(uSrc.y==1)?aCol:((uSrc.y==2)?aSpc:mA); vec4 cS=(uSrc.z==1)?aCol:((uSrc.z==2)?aSpc:mS); vec4 cE=(uSrc.w==1)?aCol:((uSrc.w==2)?aSpc:mE);\n"
"  vec3 N=eyeN; vec3 dif=vec3(0.0),amb=vec3(0.0),sp=vec3(0.0);\n"
"  for(int i=0;i<uNL;i++){ vec4 L0=uLight[i*6]; // type,range,falloff,theta\n"
"   vec4 Ld=uLight[i*6+1]; vec4 La=uLight[i*6+2]; vec4 Ls=uLight[i*6+3]; vec4 Lp=uLight[i*6+4]; vec4 Ldir=uLight[i*6+5];\n"
"   int type=int(L0.x+0.5); vec3 Lv; float att=1.0;\n"
"   if(type==3){ Lv=normalize(-Ldir.xyz); }\n"
"   else { vec3 d=Lp.xyz-eyeP; float dist=length(d); Lv=d/max(dist,1e-6); if(dist>L0.y){continue;} att=1.0/max(Ld.w+La.w*dist+Ls.w*dist*dist,1e-6);\n"
"    if(type==2){ float rho=dot(-Lv,normalize(Ldir.xyz)); float ct=cos(L0.w*0.5), cp2=cos(Ldir.w*0.5); if(rho<=cp2) att=0.0; else if(rho<ct) att*=pow((rho-cp2)/(ct-cp2),L0.z); } }\n"
"   float nl=max(dot(N,Lv),0.0); dif+=Ld.rgb*nl*att; amb+=La.rgb*att;\n"
"   if(uSpec!=0 && nl>0.0){ vec3 Hh=normalize(Lv+vec3(0.0,0.0,-1.0)); float ns=max(dot(N,Hh),0.0); sp+=Ls.rgb*pow(ns,max(pw,1e-3))*att; } }\n"
"  vec3 c=cE.rgb+cA.rgb*(uAmb.rgb+amb)+cD.rgb*dif; col=vec4(clamp(c,0.0,1.0),cD.a); spc=vec4(clamp(cS.rgb*sp,0.0,1.0),1.0); }\n"
" vCol=col; vSpc=spc;\n"
" vT0=tc(0,aT0,eyeP,eyeN); vT1=tc(1,aT1,eyeP,eyeN); vT2=tc(2,aT2,eyeP,eyeN); vT3=tc(3,aT3,eyeP,eyeN);\n"
"}\n";
static const char* FS=
"#version 300 es\nprecision highp float; precision highp int;\n"
"in vec4 vCol; in vec4 vSpc; in vec2 vT0,vT1,vT2,vT3; in float vFog;\n"
"uniform sampler2D uTex0,uTex1,uTex2,uTex3; uniform ivec4 uStage[8]; // per stage: colorop,carg1,carg2 | alphaop,aarg1,aarg2, texmask\n"
"uniform vec4 uTFactor; uniform vec4 uFogCol; uniform int uFogOn; uniform int uATest,uAFunc; uniform float uARef; uniform int uSpec; uniform ivec4 uHasTex;\n"
"out vec4 o;\n"
"vec4 samp(int s){ if(s==0) return texture(uTex0,vT0); if(s==1) return texture(uTex1,vT1); if(s==2) return texture(uTex2,vT2); return texture(uTex3,vT3); }\n"
"vec4 argv(int a, vec4 cur, vec4 tex, vec4 tmp){ int k=a&15; vec4 v; if(k==0) v=vCol; else if(k==1) v=cur; else if(k==2) v=tex; else if(k==3) v=uTFactor; else if(k==4) v=vec4(vSpc.rgb,vSpc.a); else v=tmp;\n"
" if((a&16)!=0) v=1.0-v; if((a&32)!=0) v=vec4(v.a); return v; }\n"
"vec3 cop(int op, vec3 a1, vec3 a2, vec4 cur, vec4 tex){ vec3 r;\n"
" if(op==2) r=a1; else if(op==3) r=a2; else if(op==4) r=a1*a2; else if(op==5) r=a1*a2*2.0; else if(op==6) r=a1*a2*4.0; else if(op==7) r=a1+a2; else if(op==8) r=a1+a2-0.5; else if(op==9) r=(a1+a2-0.5)*2.0;\n"
" else if(op==10) r=a1-a2; else if(op==11) r=a1+a2-a1*a2; else if(op==12) r=a1*vCol.a+a2*(1.0-vCol.a); else if(op==13) r=a1*tex.a+a2*(1.0-tex.a); else if(op==14) r=a1*uTFactor.a+a2*(1.0-uTFactor.a);\n"
" else if(op==15) r=a1+a2*(1.0-tex.a); else if(op==16) r=a1*cur.a+a2*(1.0-cur.a); else if(op==24){ float d=dot(a1-0.5,a2-0.5)*4.0; r=vec3(d); } else r=a1*a2; return r; }\n"
"float aop(int op, float a1, float a2, vec4 cur, vec4 tex){ float r;\n"
" if(op==2) r=a1; else if(op==3) r=a2; else if(op==4) r=a1*a2; else if(op==5) r=a1*a2*2.0; else if(op==6) r=a1*a2*4.0; else if(op==7) r=a1+a2; else if(op==8) r=a1+a2-0.5; else if(op==9) r=(a1+a2-0.5)*2.0;\n"
" else if(op==10) r=a1-a2; else if(op==11) r=a1+a2-a1*a2; else if(op==12) r=a1*vCol.a+a2*(1.0-vCol.a); else if(op==13) r=a1*tex.a+a2*(1.0-tex.a); else if(op==14) r=a1*uTFactor.a+a2*(1.0-uTFactor.a);\n"
" else if(op==15) r=a1+a2*(1.0-tex.a); else if(op==16) r=a1*cur.a+a2*(1.0-cur.a); else r=a1*a2; return r; }\n"
"void main(){ vec4 cur=vCol; vec4 tmp=vec4(0.0);\n"
" for(int s=0;s<4;s++){ int cO=uStage[s*2].x; if(cO==1) break; int aO=uStage[s*2+1].x; vec4 tex=(uHasTex[s]!=0)?samp(s):vec4(1.0);\n"
"  vec3 a1=argv(uStage[s*2].y,cur,tex,tmp).rgb; vec3 a2=argv(uStage[s*2].z,cur,tex,tmp).rgb;\n"
"  float b1=argv(uStage[s*2+1].y,cur,tex,tmp).a; float b2=argv(uStage[s*2+1].z,cur,tex,tmp).a;\n"
"  vec3 rc=cop(cO,a1,a2,cur,tex); float ra=(aO==1)?cur.a:aop(aO,b1,b2,cur,tex);\n"
"  if(uStage[s*2].w==1) tmp=vec4(rc,ra); else cur=vec4(rc,ra); }\n"
" vec4 c=cur; if(uSpec!=0) c.rgb+=vSpc.rgb;\n"
" if(uFogOn!=0) c.rgb=mix(uFogCol.rgb,c.rgb,clamp(vFog,0.0,1.0));\n"
" if(uATest!=0){ float a=c.a, r=uARef; bool pass; if(uAFunc==1) pass=false; else if(uAFunc==2) pass=a<r; else if(uAFunc==3) pass=a==r; else if(uAFunc==4) pass=a<=r; else if(uAFunc==5) pass=a>r; else if(uAFunc==6) pass=a!=r; else if(uAFunc==7) pass=a>=r; else pass=true; if(!pass) discard; }\n"
" o=c; }\n";
static GLuint mk(GLenum t,const char*s){GLuint h=glCreateShader(t);glShaderSource(h,1,&s,0);glCompileShader(h);GLint ok;glGetShaderiv(h,GL_COMPILE_STATUS,&ok);if(!ok){char b[4096];glGetShaderInfoLog(h,4096,0,b);fprintf(stderr,"shader error: %s\n",b);exit(1);}return h;}
#define UL(n) glGetUniformLocation(prog,n)
void gfx_init(int w,int h){W_=w;H_=h;
 prog=glCreateProgram();glAttachShader(prog,mk(GL_VERTEX_SHADER,VS));glAttachShader(prog,mk(GL_FRAGMENT_SHADER,FS));glLinkProgram(prog);
 GLint ok;glGetProgramiv(prog,GL_LINK_STATUS,&ok);if(!ok){char b[4096];glGetProgramInfoLog(prog,4096,0,b);fprintf(stderr,"link error: %s\n",b);exit(1);}
 glUseProgram(prog);
 U_W=UL("uW");U_V=UL("uV");U_P=UL("uP");U_NM=UL("uNM");U_RHW=UL("uRHW");U_VP=UL("uVP");U_LIGHTING=UL("uLighting");U_NL=UL("uNL");U_MAT=UL("uMat");U_AMB=UL("uAmb");U_SRC=UL("uSrc");
 U_LIGHT=UL("uLight");U_FOG=UL("uFog");U_TFACTOR=UL("uTFactor");U_STG=UL("uStage");U_AREF=UL("uARef");U_AFUNC=UL("uAFunc");U_ATEST=UL("uATest");U_SPEC=UL("uSpec");U_FOGCOL=UL("uFogCol");U_FOGP=UL("uFogMode");
 for(int i=0;i<4;i++){char n[16];sprintf(n,"uTex%d",i);glUniform1i(UL(n),i);}
 ident(xf_world);ident(xf_view);ident(xf_proj);for(int i=0;i<8;i++)ident(xf_tex[i]);
 glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
 glGenTextures(1,&fbo_tex);glBindTexture(GL_TEXTURE_2D,fbo_tex);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,0);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
 glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,fbo_tex,0);
 glGenRenderbuffers(1,&fbo_rb);glBindRenderbuffer(GL_RENDERBUFFER,fbo_rb);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH24_STENCIL8,w,h);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_STENCIL_ATTACHMENT,GL_RENDERBUFFER,fbo_rb);
 if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){fprintf(stderr,"FBO incomplete\n");exit(1);}
 // D3D defaults
 rs[7]=1;rs[9]=2;rs[14]=1;rs[19]=2;rs[20]=1;rs[22]=3;rs[23]=4;rs[25]=8;rs[27]=0;rs[137]=1;rs[145]=1;rs[146]=2;rs[147]=0;rs[148]=0;rs[60]=0xffffffff;rs[168]=15;rs[36]=0;rs[37]=0x3f800000;rs[24]=0;
 for(int s=0;s<8;s++){tss[s][13]=tss[s][14]=1;tss[s][16]=tss[s][17]=1;tss[s][1]=(s==0)?4:1;tss[s][2]=2;tss[s][3]=1;tss[s][4]=(s==0)?2:1;tss[s][5]=2;tss[s][6]=1;tss[s][11]=s;}
 glEnable(GL_DEPTH_TEST);
}
// ---------- textures
static void to_rgba(int fmt,int w,int h,const u8*d,int pitch,u8*out){
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){u8*o=out+(y*w+x)*4;const u8*p;
  switch(fmt){
  case 21:p=d+y*pitch+x*4;o[0]=p[2];o[1]=p[1];o[2]=p[0];o[3]=p[3];break;
  case 22:p=d+y*pitch+x*4;o[0]=p[2];o[1]=p[1];o[2]=p[0];o[3]=255;break;
  case 23:{p=d+y*pitch+x*2;u16 v=p[0]|p[1]<<8;o[0]=((v>>11)&31)*255/31;o[1]=((v>>5)&63)*255/63;o[2]=(v&31)*255/31;o[3]=255;}break;
  case 24:{p=d+y*pitch+x*2;u16 v=p[0]|p[1]<<8;o[0]=((v>>10)&31)*255/31;o[1]=((v>>5)&31)*255/31;o[2]=(v&31)*255/31;o[3]=255;}break;
  case 25:{p=d+y*pitch+x*2;u16 v=p[0]|p[1]<<8;o[0]=((v>>10)&31)*255/31;o[1]=((v>>5)&31)*255/31;o[2]=(v&31)*255/31;o[3]=(v>>15)?255:0;}break;
  case 26:{p=d+y*pitch+x*2;u16 v=p[0]|p[1]<<8;o[0]=((v>>8)&15)*17;o[1]=((v>>4)&15)*17;o[2]=(v&15)*17;o[3]=((v>>12)&15)*17;}break;
  case 50:p=d+y*pitch+x;o[0]=o[1]=o[2]=p[0];o[3]=255;break;
  case 51:p=d+y*pitch+x*2;o[0]=o[1]=o[2]=p[0];o[3]=p[1];break;
  case 28:p=d+y*pitch+x;o[0]=o[1]=o[2]=255;o[3]=p[0];break;
  default:o[0]=255;o[1]=0;o[2]=255;o[3]=255;}}}
static void c565(u16 c,u8*o){o[0]=((c>>11)&31)*255/31;o[1]=((c>>5)&63)*255/63;o[2]=(c&31)*255/31;}
static void dxt(int fmt,int w,int h,const u8*d,u8*out){int bw=(w+3)/4,bh=(h+3)/4,bs=fmt==0x31545844?8:16;
 for(int by=0;by<bh;by++)for(int bx=0;bx<bw;bx++){const u8*b=d+(by*bw+bx)*bs;const u8*cb=fmt==0x31545844?b:b+8;
  u16 c0=cb[0]|cb[1]<<8,c1=cb[2]|cb[3]<<8;u8 col[4][4];c565(c0,col[0]);c565(c1,col[1]);col[0][3]=col[1][3]=255;
  if(c0>c1||fmt!=0x31545844){for(int k=0;k<3;k++){col[2][k]=(2*col[0][k]+col[1][k])/3;col[3][k]=(col[0][k]+2*col[1][k])/3;}col[2][3]=col[3][3]=255;}
  else{for(int k=0;k<3;k++){col[2][k]=(col[0][k]+col[1][k])/2;col[3][k]=0;}col[2][3]=255;col[3][3]=0;}
  u32 bits=cb[4]|cb[5]<<8|cb[6]<<16|(u32)cb[7]<<24;u8 al[16];
  if(fmt==0x33545844){for(int i=0;i<16;i++){al[i]=((b[i/2]>>((i&1)*4))&15)*17;}}
  else if(fmt==0x35545844){u8 a0=b[0],a1=b[1];u8 pal[8];pal[0]=a0;pal[1]=a1;if(a0>a1){for(int k=1;k<7;k++)pal[k+1]=((7-k)*a0+k*a1)/7;}else{for(int k=1;k<5;k++)pal[k+1]=((5-k)*a0+k*a1)/5;pal[6]=0;pal[7]=255;}
   u64 ab=0;for(int k=0;k<6;k++)ab|=(u64)b[2+k]<<(8*k);for(int i=0;i<16;i++)al[i]=pal[(ab>>(3*i))&7];}
  else for(int i=0;i<16;i++)al[i]=255;
  for(int i=0;i<16;i++){int px=bx*4+(i&3),py=by*4+(i>>2);if(px>=w||py>=h)continue;u8*o=out+(py*w+px)*4;const u8*c=col[(bits>>(2*i))&3];o[0]=c[0];o[1]=c[1];o[2]=c[2];o[3]=fmt==0x31545844?c[3]:al[i];}}}
int gfx_tex_create(int w,int h,int levels,int fmt){int i=ngt++;GT*t=&gtex[i];memset(t,0,sizeof*t);t->used=1;t->w=w;t->h=h;t->levels=levels;t->fmt=fmt;glGenTextures(1,&t->id);return i;}
void gfx_tex_upload(int id,int level,int w,int h,int fmt,const u8*data,int pitch){GT*t=&gtex[id];if(!t->used)return;
 u8*rgba=malloc(w*h*4);if(fmt==0x31545844||fmt==0x33545844||fmt==0x35545844)dxt(fmt,w,h,data,rgba);else to_rgba(fmt,w,h,data,pitch,rgba);
 if(level==0&&getenv("HB_TEXDUMP")){char p[200];snprintf(p,200,"%s/t%04d_f%d.pam",getenv("HB_TEXDUMP"),id,fmt);FILE*f=fopen(p,"wb");fprintf(f,"P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n",w,h);fwrite(rgba,1,w*h*4,f);fclose(f);}
 glBindTexture(GL_TEXTURE_2D,t->id);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glTexImage2D(GL_TEXTURE_2D,level,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);free(rgba);t->loaded|=1u<<level;}
void gfx_tex_free(int id){GT*t=&gtex[id];if(t->used){glDeleteTextures(1,&t->id);t->used=0;}}
void gfx_set_texture(int s,int id){if(s<8)cur_tex[s]=id;}
// ---------- state setters
void gfx_set_transform(u32 type,const float*m){if(type==2)memcpy(xf_view,m,64);else if(type==3)memcpy(xf_proj,m,64);else if(type==256)memcpy(xf_world,m,64);else if(type>=16&&type<24)memcpy(xf_tex[type-16],m,64);}
void gfx_set_viewport(int x,int y,int w,int h,float a,float b){vp_x=x;vp_y=y;vp_w=w;vp_h=h;vp_zmin=a;vp_zmax=b;}
void gfx_set_material(const float*m){memcpy(mat,m,sizeof mat);}
void gfx_set_light(int i,const u8*l){if(i<8)memcpy(lights[i].raw,l,104);}
void gfx_light_enable(int i,int on){if(i<8)lights[i].on=on;}
void gfx_set_rs(u32 s,u32 v){if(s<256)rs[s]=v;}
void gfx_set_tss(u32 st,u32 s,u32 v){if(st<8&&s<40)tss[st][s]=v;}
static float uf(u32 v){float f;memcpy(&f,&v,4);return f;}
static GLenum cmpf(u32 v){static const GLenum t[]={GL_NEVER,GL_NEVER,GL_LESS,GL_EQUAL,GL_LEQUAL,GL_GREATER,GL_NOTEQUAL,GL_GEQUAL,GL_ALWAYS};return v>=1&&v<=8?t[v]:GL_ALWAYS;}
static GLenum blendf(u32 v){static const GLenum t[]={GL_ZERO,GL_ZERO,GL_ONE,GL_SRC_COLOR,GL_ONE_MINUS_SRC_COLOR,GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_DST_ALPHA,GL_ONE_MINUS_DST_ALPHA,GL_DST_COLOR,GL_ONE_MINUS_DST_COLOR,GL_SRC_ALPHA_SATURATE};return v>=1&&v<=11?t[v]:GL_ONE;}
static void colv(u32 c,float*o){o[0]=((c>>16)&255)/255.f;o[1]=((c>>8)&255)/255.f;o[2]=(c&255)/255.f;o[3]=((c>>24)&255)/255.f;}
static void mmul(const float*a,const float*b,float*r){float t[16];for(int i=0;i<4;i++)for(int j=0;j<4;j++){float s=0;for(int k=0;k<4;k++)s+=a[i*4+k]*b[k*4+j];t[i*4+j]=s;}memcpy(r,t,64);}
static void normal_matrix(const float*wv,float*out9){ // inverse transpose of upper 3x3 (D3D row-major) -> GLSL column-major mat3 applied as M*n where M=transpose(inverse(A^T))...
 float a[9]={wv[0],wv[1],wv[2],wv[4],wv[5],wv[6],wv[8],wv[9],wv[10]}; // rows of D3D matrix: n_view = n_row * A  => column vec: A^T n
 float det=a[0]*(a[4]*a[8]-a[5]*a[7])-a[1]*(a[3]*a[8]-a[5]*a[6])+a[2]*(a[3]*a[7]-a[4]*a[6]);if(fabsf(det)<1e-12f)det=1;float id=1.f/det;
 float inv[9]={(a[4]*a[8]-a[5]*a[7])*id,(a[2]*a[7]-a[1]*a[8])*id,(a[1]*a[5]-a[2]*a[4])*id,(a[5]*a[6]-a[3]*a[8])*id,(a[0]*a[8]-a[2]*a[6])*id,(a[2]*a[3]-a[0]*a[5])*id,(a[3]*a[7]-a[4]*a[6])*id,(a[1]*a[6]-a[0]*a[7])*id,(a[0]*a[4]-a[1]*a[3])*id};
 // row-vector n' = n * inv(A)^T... use n' = n * (A^-1)^T ; in row-major inv (above) is A^-1; (A^-1)^T applied to row vec == n * invT. GLSL mat3 column-major with M*n_col: M = (invT)^T = inv.
 for(int i=0;i<9;i++)out9[i]=inv[i];}
// ---------- drawing
static float vbuf[65536*(4+3+4+4+8*4)];
void gfx_clear(u32 flags,u32 color,float z,u32 stencil){float c[4];colv(color,c);
 glBindFramebuffer(GL_FRAMEBUFFER,fbo);glDisable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);glDepthMask(GL_TRUE);
 GLbitfield m=0;if(flags&1){glClearColor(c[0],c[1],c[2],c[3]);m|=GL_COLOR_BUFFER_BIT;}if(flags&2){glClearDepthf(z);m|=GL_DEPTH_BUFFER_BIT;}if(flags&4){glClearStencil(stencil);m|=GL_STENCIL_BUFFER_BIT;}
 if(m)glClear(m);}
static void apply_sampler(int s,GT*t){u32 mag=tss[s][16],mn=tss[s][17],mp=tss[s][18];
 int vl=0;while(vl<t->levels&&(t->loaded>>vl&1))vl++;if(!vl)vl=1;
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,vl-1);
 GLenum minf;if(vl>1&&mp>=2)minf=(mn>=2)?GL_LINEAR_MIPMAP_LINEAR:GL_NEAREST_MIPMAP_LINEAR;else if(vl>1&&mp==1)minf=(mn>=2)?GL_LINEAR_MIPMAP_NEAREST:GL_NEAREST_MIPMAP_NEAREST;else minf=(mn>=2)?GL_LINEAR:GL_NEAREST;
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,minf);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,mag>=2?GL_LINEAR:GL_NEAREST);
 static const GLenum wr[]={GL_REPEAT,GL_REPEAT,GL_MIRRORED_REPEAT,GL_CLAMP_TO_EDGE,GL_CLAMP_TO_EDGE,GL_MIRRORED_REPEAT};
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,wr[tss[s][13]<6?tss[s][13]:1]);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,wr[tss[s][14]<6?tss[s][14]:1]);}
static int fvf_layout(u32 f,int*po,int*no,int*co,int*so,int to[8],int*rhw,int*stride){
 int o=0;u32 pos=f&0xe;*rhw=0;*po=0;
 if(pos==0x4){*rhw=1;o=16;}else if(pos==0x2){o=12;}else if(pos>=0x6){int nb=(pos-0x2)/2-1;o=12+4*nb;if(f&0x1000)o+=4;} else o=0;
 *no=-1;*co=-1;*so=-1;for(int i=0;i<8;i++)to[i]=-1;
 if(f&0x10){*no=o;o+=12;}if(f&0x20)o+=4;if(f&0x40){*co=o;o+=4;}if(f&0x80){*so=o;o+=4;}
 int nt=(f>>8)&15;for(int i=0;i<nt&&i<8;i++){to[i]=o;int fm=(f>>(16+2*i))&3;o+=fm==0?8:fm==1?12:fm==2?16:4;}
 *stride=o;return nt;}
static void dcol(u32 c,float*o){o[0]=((c>>16)&255)/255.f;o[1]=((c>>8)&255)/255.f;o[2]=(c&255)/255.f;o[3]=((c>>24)&255)/255.f;}
static int ndraws;
void gfx_draw(int prim,int primcount,u32 fvf,const u8*verts,int stride,int vcount,const u16*idx,int idxcount,int basevert){
 extern int hb_frame;static int gl_log=-1,gl_fr=-1;if(gl_log<0){gl_log=getenv("HB_GFXLOG")?1:0;gl_fr=getenv("HB_GFXLOG_FRAME")?atoi(getenv("HB_GFXLOG_FRAME")):-1;}if(gl_fr>=0&&hb_frame!=gl_fr)gl_log=0;else if(gl_fr>=0)gl_log=1;if(gl_fr>=0&&hb_frame==gl_fr){gl_log=1;}if(gl_log)fprintf(stderr,"[draw prim=%d n=%d fvf=%x stride=%d vc=%d vp=%d,%d,%d,%d tex=%d ztest=%u zw=%u blend=%u cull=%u light=%u]\n",prim,primcount,fvf,stride,vcount,vp_x,vp_y,vp_w,vp_h,cur_tex[0],rs[7],rs[14],rs[27],rs[22],rs[137]);
 int po,no,co,so,to[8],rhw,fs;int nt=fvf_layout(fvf,&po,&no,&co,&so,to,&rhw,&fs);if(stride<=0)stride=fs;
 int lo=0,hi=vcount-1;
 if(idx){int mn=0x7fffffff,mx=-1;for(int i=0;i<idxcount;i++){int v=idx[i]+basevert;if(v<mn)mn=v;if(v>mx)mx=v;}lo=mn;hi=mx;if(mx<0)return;}
 int n=hi-lo+1;if(n<=0||n>65536)return;
 const int VS_=4+3+4+4+16;float*o=vbuf;
 for(int i=0;i<n;i++){const u8*v=verts+(size_t)(lo+i)*stride;float*d=o+i*VS_;
  d[0]=((float*)v)[0];d[1]=((float*)v)[1];d[2]=((float*)v)[2];d[3]=rhw?((float*)v)[3]:1.f;
  if(no>=0){memcpy(d+4,v+no,12);}else{d[4]=d[5]=0;d[6]=1;}
  if(co>=0){u32 c;memcpy(&c,v+co,4);dcol(c,d+7);}else{d[7]=d[8]=d[9]=d[10]=1;}
  if(so>=0){u32 c;memcpy(&c,v+so,4);dcol(c,d+11);}else{d[11]=d[12]=d[13]=0;d[14]=1;}
  for(int t=0;t<4;t++){float*u=d+15+t*4;u[0]=u[1]=u[2]=0;u[3]=1;if(to[t]>=0){int fm=(fvf>>(16+2*t))&3;const float*s=(const float*)(v+to[t]);u[0]=s[0];u[1]=fm==3?0:s[1];if(fm==1)u[2]=s[2];}}
 }
 glBindFramebuffer(GL_FRAMEBUFFER,fbo);
 glViewport(vp_x,H_-vp_y-vp_h,vp_w,vp_h);glDepthRangef(vp_zmin,vp_zmax);
 glUseProgram(prog);
 // fixed state
 if(rs[7])glEnable(GL_DEPTH_TEST);else glDisable(GL_DEPTH_TEST);glDepthFunc(cmpf(rs[23]));glDepthMask(rs[14]?GL_TRUE:GL_FALSE);
 u32 cull=rs[22];if(cull==1)glDisable(GL_CULL_FACE);else{glEnable(GL_CULL_FACE);glCullFace(cull==2?GL_BACK:GL_FRONT);}
 if(rs[27]){glEnable(GL_BLEND);glBlendFunc(blendf(rs[19]),blendf(rs[20]));}else glDisable(GL_BLEND);
 u32 cw=rs[168];glColorMask(cw&1,cw>>1&1,cw>>2&1,cw>>3&1);
 // uniforms
 float wv[16],tmp[16];mmul(xf_world,xf_view,wv);(void)tmp;
 glUniformMatrix4fv(U_W,1,GL_FALSE,xf_world);glUniformMatrix4fv(U_V,1,GL_FALSE,xf_view);glUniformMatrix4fv(U_P,1,GL_FALSE,xf_proj);
 float nm[9];normal_matrix(wv,nm);glUniformMatrix3fv(U_NM,1,GL_FALSE,nm);
 glUniform1i(U_RHW,rhw);glUniform2f(U_VP,(float)vp_w,(float)vp_h);
 int lighting=rs[137]&&no>=0&&!rhw;glUniform1i(U_LIGHTING,lighting);
 float lu[8*6*4];int nl=0;
 for(int i=0;i<8&&lighting;i++)if(lights[i].on){const u8*r=lights[i].raw;float L[26];memcpy(L,r,104);float*q=lu+nl*24;
  u32 type=*(u32*)r;float dif[4],am[4],sp[4];memcpy(dif,L+1,16);memcpy(am,L+9,16);memcpy(sp,L+5,16);
  // D3DLIGHT8: Type,Diffuse[4],Specular[4],Ambient[4],Position[3],Direction[3],Range,Falloff,Atten0,1,2,Theta,Phi
  memcpy(dif,L+1,16);memcpy(sp,L+5,16);memcpy(am,L+9,16);
  float pos[3]={L[13],L[14],L[15]},dir[3]={L[16],L[17],L[18]};float range=L[19],fall=L[20],a0=L[21],a1=L[22],a2=L[23],th=L[24],ph=L[25];
  // to view space (row vectors): p*V ; direction w=0
  float pv[3],dv[3];for(int c=0;c<3;c++){pv[c]=pos[0]*xf_view[c]+pos[1]*xf_view[4+c]+pos[2]*xf_view[8+c]+xf_view[12+c];dv[c]=dir[0]*xf_view[c]+dir[1]*xf_view[4+c]+dir[2]*xf_view[8+c];}
  q[0]=(float)type;q[1]=range;q[2]=fall;q[3]=th;memcpy(q+4,dif,12);q[7]=a0;memcpy(q+8,am,12);q[11]=a1;memcpy(q+12,sp,12);q[15]=a2;memcpy(q+16,pv,12);q[19]=0;memcpy(q+20,dv,12);q[23]=ph;nl++;}
 glUniform1i(U_NL,nl);if(nl)glUniform4fv(U_LIGHT,nl*6,lu);
 float mu[5*4];memcpy(mu,mat,17*4);memset(mu+17,0,12);glUniform4fv(U_MAT,5,mu);
 float am[4];colv(rs[139],am);glUniform4fv(U_AMB,1,am);
 glUniform4i(U_SRC,rs[145],rs[147],rs[146],rs[148]);glUniform1i(U_SPEC,rs[29]&&so>=0||(lighting&&rs[29]));
 float tf[4];colv(rs[60],tf);glUniform4fv(U_TFACTOR,1,tf);
 // fog
 float fogc[4];colv(rs[34],fogc);glUniform4fv(U_FOGCOL,1,fogc);glUniform1i(glGetUniformLocation(prog,"uFogOn"),rs[28]?1:0);
 int fm=rs[28]?(rs[140]?rs[140]:rs[35]):0;if(rhw)fm=0;glUniform2i(U_FOGP,fm,0);glUniform4f(U_FOG,uf(rs[36]),uf(rs[37]),uf(rs[38]),0);
 glUniform1i(U_ATEST,rs[15]);glUniform1i(U_AFUNC,rs[25]);glUniform1f(U_AREF,(rs[24]&255)/255.f);
 // stages
 int stg[8*4];int has[4]={0,0,0,0};int tci[4],tfl[4];float tm[4*16];
 for(int s=0;s<4;s++){int on=1;stg[s*8+0]=tss[s][1];stg[s*8+1]=tss[s][2];stg[s*8+2]=tss[s][3];stg[s*8+3]=0;stg[s*8+4]=tss[s][4];stg[s*8+5]=tss[s][5];stg[s*8+6]=tss[s][6];stg[s*8+7]=0;(void)on;
  int tid=cur_tex[s];has[s]=tid>0&&gtex[tid].used;
  if(s==0&&!has[0]&&0){}
  tci[s]=tss[s][11];tfl[s]=tss[s][24];memcpy(tm+s*16,xf_tex[s],64);
  glActiveTexture(GL_TEXTURE0+s);if(has[s]){glBindTexture(GL_TEXTURE_2D,gtex[tid].id);apply_sampler(s,&gtex[tid]);}}
 glUniform4iv(U_STG,8,stg);
 {GLint l=glGetUniformLocation(prog,"uHasTex");glUniform4i(l,has[0],has[1],has[2],has[3]);}
 glUniformMatrix4fv(glGetUniformLocation(prog,"uTM"),4,GL_FALSE,tm);
 {int tfm[4];for(int s=0;s<4;s++)tfm[s]=tfl[s];glUniform4i(glGetUniformLocation(prog,"uTF"),tfm[0],tfm[1],tfm[2],tfm[3]);
  // texcoord index: low bits = set, high bits mode; set index remap via shader attribs (we only remap when index!=stage)
  int ci[4];for(int s=0;s<4;s++)ci[s]=tci[s];glUniform4i(glGetUniformLocation(prog,"uTCI0"),ci[0],ci[1],ci[2],ci[3]);}
 // attributes (interleaved)
 static GLuint vao=0,vbo=0,ebo=0;if(!vao){glGenVertexArrays(1,&vao);glGenBuffers(1,&vbo);glGenBuffers(1,&ebo);}
 glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,n*VS_*4,o,GL_STREAM_DRAW);
 int offs[8]={0,4,7,11,15,19,23,27};int comps[8]={4,3,4,4,4,4,4,4};
 for(int a=0;a<8;a++){glEnableVertexAttribArray(a);glVertexAttribPointer(a,comps[a],GL_FLOAT,GL_FALSE,VS_*4,(void*)(size_t)(offs[a]*4));}
 GLenum mode;int cnt;
 switch(prim){case 1:mode=GL_POINTS;cnt=primcount;break;case 2:mode=GL_LINES;cnt=primcount*2;break;case 3:mode=GL_LINE_STRIP;cnt=primcount+1;break;case 4:mode=GL_TRIANGLES;cnt=primcount*3;break;case 5:mode=GL_TRIANGLE_STRIP;cnt=primcount+2;break;default:mode=GL_TRIANGLE_FAN;cnt=primcount+2;break;}
 if(idx){static u16 ib[1<<18];int m=cnt<(1<<18)?cnt:(1<<18);for(int i=0;i<m;i++)ib[i]=idx[i]+basevert-lo;glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);glBufferData(GL_ELEMENT_ARRAY_BUFFER,m*2,ib,GL_STREAM_DRAW);glDrawElements(mode,m,GL_UNSIGNED_SHORT,0);}
 else glDrawArrays(mode,0,cnt<n?cnt:n);
 ndraws++;
 if(g_trace>1){GLenum e=glGetError();if(e)fprintf(stderr,"[gl error %x]\n",e);}
}
// blit internal framebuffer (640x480) to the current window framebuffer with aspect fit
void gfx_present_to(int ww,int wh){
 glBindFramebuffer(GL_READ_FRAMEBUFFER,fbo);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
 glDisable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
 float sx=(float)ww/W_,sy=(float)wh/H_,s=sx<sy?sx:sy;int dw=(int)(W_*s),dh=(int)(H_*s);int dx=(ww-dw)/2,dy=(wh-dh)/2;
 glBlitFramebuffer(0,0,W_,H_,dx,dy,dx+dw,dy+dh,GL_COLOR_BUFFER_BIT,GL_LINEAR);glBindFramebuffer(GL_FRAMEBUFFER,fbo);}
void gfx_present(void){}
int gfx_draw_count(void){int n=ndraws;ndraws=0;return n;}
