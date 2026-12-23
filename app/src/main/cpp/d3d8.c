// IDirect3D8 / IDirect3DDevice8 (+ resources) on top of gfx.h
#include "com.h"
#include "gfx.h"
#define VW 640
#define VH 480
static u32 ref_add(void){u32 o=THIS;ST32(o+4,LD32(o+4)+1);return LD32(o+4);}
static u32 ref_rel(void){u32 o=THIS;u32 r=LD32(o+4)-1;ST32(o+4,r);return r;}
static u32 qi_fail(void){return 0x80004002;}
static u32 dev_obj;
static u32 get_device(void){ST32(ARG(1),dev_obj);return 0;}
// ---------- textures / surfaces
typedef struct{int w,h,levels,fmt,gid,used;u32 addr[16];u32 pitch[16];int lw[16],lh[16];}Tex;
static Tex tex[512];
static int fmt_bpp(int f){switch(f){case 21:case 22:return 32;case 23:case 24:case 25:case 26:case 51:return 16;case 50:case 28:return 8;default:return 32;}}
static u32 level_size(int f,int w,int h,u32*pitch){
 if(f==0x31545844){int bw=(w+3)/4,bh=(h+3)/4;*pitch=bw*8;return bw*bh*8;}
 if(f==0x33545844||f==0x35545844||f==0x32545844||f==0x34545844){int bw=(w+3)/4,bh=(h+3)/4;*pitch=bw*16;return bw*bh*16;}
 *pitch=w*fmt_bpp(f)/8;return *pitch*h;}
static void tex_upload_level(Tex*t,int l){gfx_tex_upload(t->gid,l,t->lw[l],t->lh[l],t->fmt,M+t->addr[l],t->pitch[l]);}
static u32 t_lockrect(void){extern int g_trace;u32 o=THIS;Tex*t=&tex[OBJ_USER(o)];int l=ARG(1);if(g_trace)fprintf(stderr,"[TLOCK id=%d l=%d]\n",(int)OBJ_USER(o),l);u32 lr=ARG(2);if(l>=t->levels)return 0x8876086c;
 ST32(lr,t->pitch[l]);ST32(lr+4,t->addr[l]);return 0;}
static u32 t_unlockrect(void){extern int g_trace;u32 o=THIS;if(g_trace)fprintf(stderr,"[TUNLOCK id=%d l=%d]\n",(int)OBJ_USER(o),ARG(1));Tex*t=&tex[OBJ_USER(o)];tex_upload_level(t,ARG(1));return 0;}
static u32 t_levelcount(void){return tex[OBJ_USER(THIS)].levels;}
static u32 t_getlevel(void){return 0;}
static u32 t_release(void){u32 o=THIS;u32 r=LD32(o+4)-1;ST32(o+4,r);if(r==0){Tex*t=&tex[OBJ_USER(o)];gfx_tex_free(t->gid);t->used=0;}return r;}
extern const ComM SURFM[];
static u32 t_getsurf(void){extern int g_trace;u32 o=THIS;if(g_trace)fprintf(stderr,"[GSL ret=%x id=%d lvl=%d]\n",LD32(esp),(int)OBJ_USER(o),(int)ARG(1));u32 s=com_new("IDirect3DSurface8",SURFM,11,OBJ_USER(o),ARG(1));ST32(ARG(2),s);return 0;}
static u32 t_desc(void){u32 o=THIS;Tex*t=&tex[OBJ_USER(o)];int l=ARG(1);u32 d=ARG(2);memset(M+d,0,32);ST32(d,t->fmt);ST32(d+4,3);ST32(d+8,0);ST32(d+12,1);ST32(d+16,t->lw[l]*t->lh[l]*4);ST32(d+24,t->lw[l]);ST32(d+28,t->lh[l]);return 0;}
static u32 t_getdev(void){return 0;}
static const ComM TEXM[]={{"QueryInterface",3,qi_fail},{"AddRef",1,ref_add},{"Release",1,t_release},{"GetDevice",2,get_device},{"SetPrivateData",5,0},{"GetPrivateData",4,0},{"FreePrivateData",2,0},
 {"SetPriority",2,0},{"GetPriority",1,0},{"PreLoad",1,0},{"GetType",1,0},{"SetLOD",2,0},{"GetLOD",1,0},{"GetLevelCount",1,t_levelcount},{"GetLevelDesc",3,t_desc},{"GetSurfaceLevel",3,t_getsurf},
 {"LockRect",4,t_lockrect},{"UnlockRect",2,t_unlockrect},{"AddDirtyRect",2,0}};
static u32 s_lockrect(void){extern int g_trace;u32 o=THIS;if(g_trace)fprintf(stderr,"[SLOCK id=%d l=%d]\n",(int)OBJ_USER(o),(int)OBJ_USER2(o));Tex*t=&tex[OBJ_USER(o)];int l=OBJ_USER2(o);u32 lr=ARG(1);ST32(lr,t->pitch[l]);ST32(lr+4,t->addr[l]);return 0;}
static u32 s_unlockrect(void){extern int g_trace;u32 o=THIS;if(g_trace)fprintf(stderr,"[SUNLOCK id=%d l=%d]\n",(int)OBJ_USER(o),(int)OBJ_USER2(o));Tex*t=&tex[OBJ_USER(o)];tex_upload_level(t,OBJ_USER2(o));return 0;}
static u32 s_desc(void){u32 o=THIS;Tex*t=&tex[OBJ_USER(o)];int l=OBJ_USER2(o);u32 d=ARG(1);memset(M+d,0,32);ST32(d,t->fmt);ST32(d+4,1);ST32(d+12,1);ST32(d+16,t->lw[l]*t->lh[l]*4);ST32(d+24,t->lw[l]);ST32(d+28,t->lh[l]);return 0;}
const ComM SURFM[]={{"QueryInterface",3,qi_fail},{"AddRef",1,ref_add},{"Release",1,ref_rel},{"GetDevice",2,get_device},{"SetPrivateData",5,0},{"GetPrivateData",4,0},{"FreePrivateData",2,0},
 {"GetContainer",3,0},{"GetDesc",2,s_desc},{"LockRect",4,s_lockrect},{"UnlockRect",1,s_unlockrect}};
// ---------- buffers (live in guest memory)
static u32 vb_lock(void){u32 o=THIS;ST32(ARG(3),OBJ_USER(o)+ARG(1));return 0;}
static u32 vb_unlock(void){return 0;}
static u32 vb_release(void){u32 o=THIS;u32 r=LD32(o+4)-1;ST32(o+4,r);return r;}
static u32 vb_desc(void){return 0;}
static const ComM VBM[]={{"QueryInterface",3,qi_fail},{"AddRef",1,ref_add},{"Release",1,vb_release},{"GetDevice",2,get_device},{"SetPrivateData",5,0},{"GetPrivateData",4,0},{"FreePrivateData",2,0},
 {"SetPriority",2,0},{"GetPriority",1,0},{"PreLoad",1,0},{"GetType",1,0},{"Lock",5,vb_lock},{"Unlock",1,vb_unlock},{"GetDesc",2,vb_desc}};
// ---------- device
static u32 cur_fvf,cur_stream,cur_stride,cur_ib,cur_ibbase;static int cur_texid[8];static u32 cur_tex_obj[8];
static u32 backbuf_obj;
static u32 d_addref(void){return ref_add();}
static u32 d_testcoop(void){return 0;}
static u32 d_avail(void){return 128*1024*1024;}
static u32 d_getcaps(void){u32 c=ARG(1);memset(M+c,0,212);
 ST32(c,1);ST32(c+8,0x20000);ST32(c+12,0x20000000|0x800);ST32(c+16,0x20|0x80);ST32(c+20,1);ST32(c+24,1);
 ST32(c+28,0x10000|0x40000|0x2000|0x400|0x40|0x1000|0x20|0x8|0x10);ST32(c+32,0x2|0x4|0x8|0x80|0x1);
 ST32(c+36,0x1|0x10|0x20|0x80|0x100|0x400|0x800|0x4000|0x20000|0x40000);ST32(c+40,0xff);ST32(c+44,0x1fff);ST32(c+48,0x1fff);ST32(c+52,0xff);ST32(c+56,0x1|0x2|0x20|0x1000);
 ST32(c+60,0x1|0x2|0x4|0x8|0x40|0x80|0x400|0x800);ST32(c+64,0x7000000|0x300|0x3000000|0x30000|0x700);ST32(c+76,0x1|0x2|0x4|0x8|0x10);
 ST32(c+88,2048);ST32(c+92,2048);ST32(c+100,8192);ST32(c+104,2048);ST32(c+108,1);STF(c+112,1e10);ST32(c+136,0xff);ST32(c+140,8);
 ST32(c+144,0x3fffffff);ST32(c+148,2);ST32(c+152,2);ST32(c+156,0x1|0x2|0x4|0x8|0x20);ST32(c+160,8);ST32(c+164,6);ST32(c+180,0xfffff);ST32(c+184,0xffff);ST32(c+188,16);ST32(c+192,256);
 ST32(c+196,0xfffe0101);ST32(c+200,96);ST32(c+204,0xffff0101);STF(c+208,1);STF(c+176,64);return 0;}
static u32 d_getdisp(void){u32 m=ARG(1);ST32(m,VW);ST32(m+4,VH);ST32(m+8,60);ST32(m+12,22);return 0;}
static u32 d_getbb(void){ST32(ARG(3),backbuf_obj);return 0;}
static u32 d_present(void){extern void platform_present(void);gfx_present();platform_present();return 0;}
static int alloc_tex(int w,int h,int levels,int fmt){int i;for(i=1;i<512;i++)if(!tex[i].used)break;Tex*t=&tex[i];memset(t,0,sizeof*t);t->used=1;t->w=w;t->h=h;t->fmt=fmt;
 if(!levels){levels=1;int a=w>h?w:h;while(a>1){a>>=1;levels++;}}if(levels>16)levels=16;t->levels=levels;int lw=w,lh=h;
 for(int l=0;l<levels;l++){t->lw[l]=lw;t->lh[l]=lh;u32 sz=level_size(fmt,lw,lh,&t->pitch[l]);t->addr[l]=gh_alloc(sz,1);if(lw>1)lw>>=1;if(lh>1)lh>>=1;}
 t->gid=gfx_tex_create(w,h,levels,fmt);return i;}
static u32 d_createtex(void){ // this,w,h,levels,usage,fmt,pool,pp
extern int g_trace; int i=alloc_tex(ARG(1),ARG(2),ARG(3),ARG(5));if(g_trace)fprintf(stderr,"[CT gid=%d id=%d %dx%d lv=%d usage=%x fmt=%d pool=%d]\n",tex[i].gid,i,ARG(1),ARG(2),ARG(3),ARG(4),ARG(5),ARG(6));u32 o=com_new("IDirect3DTexture8",TEXM,19,i,0);ST32(ARG(7),o);return 0;}
static u32 d_createvb(void){u32 len=ARG(1);u32 buf=gh_alloc(len,1);u32 o=com_new("IDirect3DVertexBuffer8",VBM,14,buf,len);ST32(ARG(5),o);return 0;}
static u32 d_createib(void){u32 len=ARG(1);u32 buf=gh_alloc(len,1);u32 o=com_new("IDirect3DIndexBuffer8",VBM,14,buf,len);ST32(ARG(5),o);return 0;}
static u32 d_creatert(void){int i=alloc_tex(ARG(1),ARG(2),1,ARG(3));u32 s=com_new("IDirect3DSurface8",SURFM,11,i,0);ST32(ARG(6),s);return 0;}
static u32 d_createimgsurf(void){int i=alloc_tex(ARG(1),ARG(2),1,ARG(3));u32 s=com_new("IDirect3DSurface8",SURFM,11,i,0);ST32(ARG(4),s);return 0;}
static u32 d_createds(void){int i=alloc_tex(ARG(1),ARG(2),1,ARG(3));u32 s=com_new("IDirect3DSurface8",SURFM,11,i,0);ST32(ARG(5),s);return 0;}
static u32 d_beginscene(void){return 0;} static u32 d_endscene(void){return 0;}
static u32 d_clear(void){gfx_clear(ARG(3),ARG(4),*(float*)&(u32){ARG(5)},ARG(6));return 0;}
static u32 d_settransform(void){float m[16];for(int i=0;i<16;i++)memcpy(&m[i],M+ARG(2)+4*i,4);gfx_set_transform(ARG(1),m);return 0;}
static u32 d_multransform(void){return 0;}
static u32 d_setviewport(void){u32 v=ARG(1);float a,b;memcpy(&a,M+v+16,4);memcpy(&b,M+v+20,4);gfx_set_viewport(LD32(v),LD32(v+4),LD32(v+8),LD32(v+12),a,b);return 0;}
static u32 d_setmaterial(void){float m[17];for(int i=0;i<17;i++)memcpy(&m[i],M+ARG(1)+4*i,4);gfx_set_material(m);return 0;}
static u32 d_setlight(void){gfx_set_light(ARG(1),M+ARG(2));return 0;}
static u32 d_lightenable(void){gfx_light_enable(ARG(1),ARG(2));return 0;}
static u32 d_setrs(void){gfx_set_rs(ARG(1),ARG(2));return 0;}
static u32 d_setcurtex(void){u32 s=ARG(1),t=ARG(2);cur_tex_obj[s&7]=t;int id=0;if(t){u32 u=OBJ_USER(t);id=tex[u].gid;}gfx_set_texture(s,id);return 0;}
static u32 d_gettex(void){ST32(ARG(2),cur_tex_obj[ARG(1)&7]);return 0;}
static u32 d_settss(void){gfx_set_tss(ARG(1),ARG(2),ARG(3));return 0;}
static u32 d_setvs(void){cur_fvf=ARG(1);return 0;}
static u32 d_setstream(void){cur_stream=ARG(2)?OBJ_USER(ARG(2)):0;cur_stride=ARG(3);return 0;}
static u32 d_setindices(void){cur_ib=ARG(1)?OBJ_USER(ARG(1)):0;cur_ibbase=ARG(2);return 0;}
static int prim_verts(int type,int n){switch(type){case 1:return n;case 2:return n*2;case 3:return n+1;case 4:return n*3;case 5:case 6:return n+2;}return n;}
static u32 d_drawprim(void){int type=ARG(1),start=ARG(2),n=ARG(3);int vc=prim_verts(type,n);gfx_draw(type,n,cur_fvf,M+cur_stream+start*cur_stride,cur_stride,vc,0,0,0);return 0;}
static u32 d_drawidx(void){int type=ARG(1),minv=ARG(2),nv=ARG(3),start=ARG(4),n=ARG(5);int ic=prim_verts(type,n);
 gfx_draw(type,n,cur_fvf,M+cur_stream,cur_stride,nv+minv,(const u16*)(M+cur_ib)+start,ic,cur_ibbase);return 0;}
static int fvf_stride(u32 f){int s=0;if((f&0xe)==0x2)s+=12;else if((f&0xe)==0x4)s+=16;int nb=((f&0xe)-2)/2;(void)nb;
 u32 pos=f&0xe;if(pos==0x6)s+=16;else if(pos==0x8)s+=20;else if(pos==0xa)s+=24;else if(pos==0xc)s+=28;
 if(f&0x10)s+=12;if(f&0x20)s+=4;if(f&0x40)s+=4;if(f&0x80)s+=0;int nt=(f>>8)&15;for(int i=0;i<nt;i++){int fm=(f>>(16+2*i))&3;s+=fm==0?8:fm==1?12:fm==2?16:4;}return s;}
static u32 d_drawprimup(void){int type=ARG(1),n=ARG(2);u32 d=ARG(3),stride=ARG(4);int vc=prim_verts(type,n);gfx_draw(type,n,cur_fvf,M+d,stride,vc,0,0,0);return 0;}
static u32 d_drawidxup(void){int type=ARG(1),minv=ARG(2),nv=ARG(3),n=ARG(4);u32 idx=ARG(5);int fmt=ARG(6);u32 vd=ARG(7),stride=ARG(8);int ic=prim_verts(type,n);
 if(fmt==101){u16*ib=(u16*)(M+idx);gfx_draw(type,n,cur_fvf,M+vd,stride,nv+minv,ib,ic,0);}return 0;}
static u32 d_reset(void){return 0;}
static u32 d_getdevcaps2(void){return 0;}
static u32 d_createstateblock(void){ST32(ARG(2),1);return 0;}
static u32 d_endstateblock(void){ST32(ARG(1),1);return 0;}
static u32 d_getrenderstate(void){ST32(ARG(2),0);return 0;}
static u32 d_getviewport(void){u32 v=ARG(1);memset(M+v,0,24);ST32(v+8,VW);ST32(v+12,VH);STF(v+20,1.0);return 0;}
static u32 d_getrt(void){ST32(ARG(1),backbuf_obj);return 0;}
static u32 d_setcursorpos(void){return 0;}
static u32 d_showcursor(void){return 0;}
static u32 d_copyrects(void){ // this,src,rects,n,dst,pts
 u32 s=ARG(1),d=ARG(4);if(!s||!d)return 0;Tex*a=&tex[OBJ_USER(s)];int la=OBJ_USER2(s);Tex*b=&tex[OBJ_USER(d)];int lb=OBJ_USER2(d);
 if(la>=a->levels||lb>=b->levels)return 0;
 if(a->lw[la]==b->lw[lb]&&a->lh[la]==b->lh[lb]&&a->fmt==b->fmt){u32 sz=b->pitch[lb]*(b->lh[lb]);memcpy(M+b->addr[lb],M+a->addr[la],sz);tex_upload_level(b,lb);}
 return 0;}
static u32 d_updatetex(void){u32 s=ARG(1),d=ARG(2);if(!s||!d)return 0;Tex*a=&tex[OBJ_USER(s)];Tex*b=&tex[OBJ_USER(d)];
 for(int l=0;l<b->levels&&l<a->levels;l++)if(a->lw[l]==b->lw[l]&&a->fmt==b->fmt){memcpy(M+b->addr[l],M+a->addr[l],b->pitch[l]*b->lh[l]);tex_upload_level(b,l);}return 0;}
static u32 d_validate(void){ST32(ARG(1),1);return 0;}
static u32 g_d3d_obj;
static u32 d_getdirect3d(void){ST32(ARG(1),g_d3d_obj);return 0;}
static const ComM DEVM[]={{"QueryInterface",3,qi_fail},{"AddRef",1,d_addref},{"Release",1,ref_rel},{"TestCooperativeLevel",1,d_testcoop},{"GetAvailableTextureMem",1,d_avail},
 {"ResourceManagerDiscardBytes",2,0},{"GetDirect3D",2,d_getdirect3d},{"GetDeviceCaps",2,d_getcaps},{"GetDisplayMode",2,d_getdisp},{"GetCreationParameters",2,0},
 {"SetCursorProperties",4,0},{"SetCursorPosition",4,d_setcursorpos},{"ShowCursor",2,d_showcursor},{"CreateAdditionalSwapChain",3,0},{"Reset",2,d_reset},{"Present",5,d_present},{"GetBackBuffer",4,d_getbb},
 {"GetRasterStatus",2,0},{"SetGammaRamp",3,0},{"GetGammaRamp",2,0},{"CreateTexture",8,d_createtex},{"CreateVolumeTexture",9,0},{"CreateCubeTexture",7,0},{"CreateVertexBuffer",6,d_createvb},
 {"CreateIndexBuffer",6,d_createib},{"CreateRenderTarget",7,d_creatert},{"CreateDepthStencilSurface",6,d_createds},{"CreateImageSurface",5,d_createimgsurf},{"CopyRects",6,d_copyrects},
 {"UpdateTexture",3,d_updatetex},{"GetFrontBuffer",2,0},{"SetRenderTarget",3,0},{"GetRenderTarget",2,d_getrt},{"GetDepthStencilSurface",2,d_getrt},{"BeginScene",1,d_beginscene},{"EndScene",1,d_endscene},
 {"Clear",7,d_clear},{"SetTransform",3,d_settransform},{"GetTransform",3,0},{"MultiplyTransform",3,d_multransform},{"SetViewport",2,d_setviewport},{"GetViewport",2,d_getviewport},
 {"SetMaterial",2,d_setmaterial},{"GetMaterial",2,0},{"SetLight",3,d_setlight},{"GetLight",3,0},{"LightEnable",3,d_lightenable},{"GetLightEnable",3,0},{"SetClipPlane",3,0},{"GetClipPlane",3,0},
 {"SetRenderState",3,d_setrs},{"GetRenderState",3,d_getrenderstate},{"BeginStateBlock",1,0},{"EndStateBlock",2,d_endstateblock},{"ApplyStateBlock",2,0},{"CaptureStateBlock",2,0},{"DeleteStateBlock",2,0},
 {"CreateStateBlock",3,d_createstateblock},{"SetClipStatus",2,0},{"GetClipStatus",2,0},{"GetTexture",3,d_gettex},{"SetTexture",3,d_setcurtex},{"GetTextureStageState",4,0},{"SetTextureStageState",4,d_settss},
 {"ValidateDevice",2,d_validate},{"GetInfo",4,0},{"SetPaletteEntries",3,0},{"GetPaletteEntries",3,0},{"SetCurrentTexturePalette",2,0},{"GetCurrentTexturePalette",2,0},{"DrawPrimitive",4,d_drawprim},
 {"DrawIndexedPrimitive",6,d_drawidx},{"DrawPrimitiveUP",5,d_drawprimup},{"DrawIndexedPrimitiveUP",9,d_drawidxup},{"ProcessVertices",6,0},{"CreateVertexShader",6,0},{"SetVertexShader",2,d_setvs},
 {"GetVertexShader",2,0},{"DeleteVertexShader",2,0},{"SetVertexShaderConstant",4,0},{"GetVertexShaderConstant",4,0},{"GetVertexShaderDeclaration",4,0},{"GetVertexShaderFunction",4,0},
 {"SetStreamSource",4,d_setstream},{"GetStreamSource",4,0},{"SetIndices",3,d_setindices},{"GetIndices",3,0},{"CreatePixelShader",3,0},{"SetPixelShader",2,0},{"GetPixelShader",2,0},
 {"DeletePixelShader",2,0},{"SetPixelShaderConstant",4,0},{"GetPixelShaderConstant",4,0},{"GetPixelShaderFunction",4,0},{"DrawRectPatch",4,0},{"DrawTriPatch",4,0},{"DeletePatch",2,0}};
static u32 d3d_checkfmt(void){return 0;}
static u32 d3d_create(void){ // this,adapter,type,hwnd,behavior,pp,ppdev
 u32 pp=ARG(5);if(g_trace)fprintf(stderr,"[CreateDevice bb=%ux%u fmt=%u windowed=%u zs=%u]\n",LD32(pp),LD32(pp+4),LD32(pp+8),LD32(pp+28),LD32(pp+36));
 {extern void platform_gl_init(void);platform_gl_init();}gfx_init(VW,VH);dev_obj=com_new("IDirect3DDevice8",DEVM,97,0,0);backbuf_obj=com_new("IDirect3DSurface8",SURFM,11,0,0);
 int i=alloc_tex(VW,VH,1,22);ST32(backbuf_obj+8,i);ST32(ARG(6),dev_obj);return 0;}
static u32 d3d_msaa(void){return ARG(5)==0?0:0x8876086a;}
static u32 d3d_adaptercount(void){return 1;}
static u32 d3d_ident(void){u32 p=ARG(3);memset(M+p,0,0x400);strcpy((char*)M+p,"hbrecomp");strcpy((char*)M+p+0x200+0,"Generic");ST32(p+0x1fc-0x1fc+0x200+0x100,0);return 0;}
static u32 d3d_modecount(void){return 1;}
static u32 d3d_enummode(void){u32 m=ARG(3);ST32(m,VW);ST32(m+4,VH);ST32(m+8,60);ST32(m+12,22);return 0;}
static u32 d3d_curmode(void){u32 m=ARG(2);ST32(m,VW);ST32(m+4,VH);ST32(m+8,60);ST32(m+12,22);return 0;}
static const ComM D3DM[]={{"QueryInterface",3,qi_fail},{"AddRef",1,ref_add},{"Release",1,ref_rel},{"RegisterSoftwareDevice",2,0},{"GetAdapterCount",1,d3d_adaptercount},{"GetAdapterIdentifier",4,d3d_ident},
 {"GetAdapterModeCount",2,d3d_modecount},{"EnumAdapterModes",4,d3d_enummode},{"GetAdapterDisplayMode",3,d3d_curmode},{"CheckDeviceType",6,d3d_checkfmt},{"CheckDeviceFormat",7,d3d_checkfmt},
 {"CheckDeviceMultiSampleType",6,d3d_msaa},{"CheckDepthStencilMatch",6,d3d_checkfmt},{"GetDeviceCaps",4,0},{"GetAdapterMonitor",2,0},{"CreateDevice",7,d3d_create}};
void imp_D3D8_Direct3DCreate8(void){eax=g_d3d_obj=com_new("IDirect3D8",D3DM,16,0,0);esp+=4+4;}
