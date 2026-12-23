#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
extern int g_trace; extern const char* g_root;
void rt_init(void); int rt_load_image(const char*,u32);
int hb_run(const char*dump,const char*root){
 if(root)g_root=root;
 rt_init(); if(rt_load_image(dump,0x1a6000-0x1000+0x1000)){fprintf(stderr,"load fail\n");return 1;}
 guest_run(0x4cb47e); return 0;}
#ifndef __ANDROID__
int main(int argc,char**argv){
 const char* dump=getenv("HB_DUMP")?getenv("HB_DUMP"):"hb_unpacked.bin";
 if(getenv("HB_TRACE"))g_trace=1;
 return hb_run(dump,getenv("HB_ROOT"));}
#endif
