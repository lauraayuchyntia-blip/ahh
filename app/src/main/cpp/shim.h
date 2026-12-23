#pragma once
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define ARG(n) LD32(esp+4+4*(n))
#define API(dll,name,n) static u32 name##_impl(void); void imp_##dll##_##name(void){u32 r=name##_impl();eax=r;esp+=4+4*(n);} static u32 name##_impl(void)
#define STUB(dll,name,n,val) void imp_##dll##_##name(void){if(g_trace)fprintf(stderr,"[stub " #dll "!" #name "]\n");eax=(val);esp+=4+4*(n);}
extern int g_trace;
u32 gh_alloc(u32 n,int zero); void gh_free(u32 p);
static inline const char* gstr(u32 a){return (const char*)(M+a);}
// call a stdcall guest function with args
u32 guest_call(u32 fn,int n,...);
// host events (from platform layer)
void win_push_msg(u32 msg,u32 wparam,u32 lparam);
extern int g_mouse_x,g_mouse_y,g_mouse_btn;
