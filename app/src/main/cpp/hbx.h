#pragma once
#include "rt.h"
double ld80(u32 a); void st80(u32 a,double v);
void PUSHAD(void); void POPAD(void);
void do_cpuid(void); void do_rdtsc(void);
#include <setjmp.h>
typedef struct{u32 gb;jmp_buf env;}jb_t;
jb_t* jb_slot(u32 gb); void jb_save(u32 gb); void host_longjmp(void);
#define SETJMP_SITE() do{ u32 _gb=LD32(esp+4); jb_t*_j=jb_slot(_gb); if(!setjmp(_j->env)){ jb_save(_gb); eax=0; esp+=4; } }while(0)
