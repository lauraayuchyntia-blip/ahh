#pragma once
#include "rt.h"
// Backend interface for the D3D8 fixed-function layer
void gfx_init(int w,int h);
void gfx_present(void);
void gfx_clear(u32 flags,u32 color,float z,u32 stencil);
void gfx_set_transform(u32 type,const float*m);
void gfx_set_viewport(int x,int y,int w,int h,float minz,float maxz);
void gfx_set_material(const float*m17);     // diffuse4 ambient4 specular4 emissive4 power
void gfx_set_light(int i,const u8*light);   // raw D3DLIGHT8 (104 bytes)
void gfx_light_enable(int i,int on);
void gfx_set_rs(u32 state,u32 val);
void gfx_set_tss(u32 stage,u32 state,u32 val);
int  gfx_tex_create(int w,int h,int levels,int fmt);
void gfx_tex_upload(int id,int level,int w,int h,int fmt,const u8*data,int pitch);
void gfx_tex_free(int id);
void gfx_set_texture(int stage,int id);
void gfx_draw(int prim,int primcount,u32 fvf,const u8*verts,int stride,int vcount,const u16*idx,int idxcount,int basevert);
