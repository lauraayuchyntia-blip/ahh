// Runtime for statically recompiled hamsterball.exe (x86 -> C)
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
typedef u16 __attribute__((aligned(1),may_alias)) u16u;
typedef u32 __attribute__((aligned(1),may_alias)) u32u;
typedef u64 __attribute__((aligned(1),may_alias)) u64u;
typedef float __attribute__((aligned(1),may_alias)) f32u;
typedef double __attribute__((aligned(1),may_alias)) f64u;
extern u8* M;
#define LD8(a)  (*(u8*)(M+(u32)(a)))
#define LD16(a) (*(u16u*)(M+(u32)(a)))
#define LD32(a) (*(u32u*)(M+(u32)(a)))
#define LD64(a) (*(u64u*)(M+(u32)(a)))
#define LDF(a)  (*(f32u*)(M+(u32)(a)))
#define LDD(a)  (*(f64u*)(M+(u32)(a)))
#define ST8(a,v)  (*(u8*)(M+(u32)(a))=(u8)(v))
#define ST16(a,v) (*(u16u*)(M+(u32)(a))=(u16)(v))
#define ST32(a,v) (*(u32u*)(M+(u32)(a))=(u32)(v))
#define ST64(a,v) (*(u64u*)(M+(u32)(a))=(u64)(v))
#define STF(a,v)  (*(f32u*)(M+(u32)(a))=(float)(v))
#define STD(a,v)  (*(f64u*)(M+(u32)(a))=(double)(v))
extern u32 eax,ecx,edx,ebx,esi,edi,ebp,esp,fsbase,gdf;
#define PUSH(v) do{u32 _v=(u32)(v); esp-=4; ST32(esp,_v);}while(0)
// --- lazy flags
enum {CC_NONE=0,CC_ADD,CC_SUB,CC_LOGIC,CC_INC,CC_DEC,CC_FLAGS};
extern u32 cc_op,cc_sz,cc_a,cc_b,cc_r,cc_c;
#define SETCC(op,sz,a,b,r) do{cc_op=op;cc_sz=sz;cc_a=(a);cc_b=(b);cc_r=(r);}while(0)
static inline u32 MSK(u32 sz){return sz==32?0xffffffffu:((1u<<sz)-1u);}
static inline u32 SGN(u32 sz){return 1u<<(sz-1);}
u32 fl_cf(void); u32 fl_zf(void); u32 fl_sf(void); u32 fl_of(void); u32 fl_pf(void);
u32 fl_pack(void);           // -> eflags image
void fl_unpack(u32 f);
u32 fl_cond(int cc);
static inline void SETFL(u32 f){cc_op=CC_FLAGS;cc_r=f;}
// explicit flag helpers
u32 op_adc(u32 sz,u32 a,u32 b,u32 c);
u32 op_sbb(u32 sz,u32 a,u32 b,u32 c);
u32 op_shl(u32 sz,u32 a,u32 n);
u32 op_shr(u32 sz,u32 a,u32 n);
u32 op_sar(u32 sz,u32 a,u32 n);
u32 op_rol(u32 sz,u32 a,u32 n);
u32 op_ror(u32 sz,u32 a,u32 n);
u32 op_rcl(u32 sz,u32 a,u32 n);
u32 op_rcr(u32 sz,u32 a,u32 n);
u32 op_shld(u32 sz,u32 a,u32 b,u32 n);
u32 op_shrd(u32 sz,u32 a,u32 b,u32 n);
void op_mul(u32 sz,u32 a);   // unsigned: eax/ax/al * a -> edx:eax etc
void op_imul1(u32 sz,u32 a);
u32 op_imul2(u32 sz,u32 a,u32 b);
void op_div(u32 sz,u32 a);
void op_idiv(u32 sz,u32 a);
u32 op_bsf(u32 a,u32 old); u32 op_bsr(u32 a,u32 old);
u32 op_bt(u32 a,u32 n,int mode,u32* out); // mode 0 bt,1 bts,2 btr,3 btc
// --- string ops
void op_movs(int sz,int rep); void op_stos(int sz,int rep); void op_lods(int sz,int rep);
void op_cmps(int sz,int rep); void op_scas(int sz,int rep);
// --- x87
extern double fst[8]; extern int ftop; extern u16 ffsw,ffcw; extern int fsingle;
#define ST(i) fst[(ftop+(i))&7]
#define R87(x) (fsingle?(double)(float)(x):(double)(x))
static inline void fpush(double v){ftop=(ftop-1)&7;fst[ftop]=v;}
static inline double fpop(void){double v=fst[ftop];ftop=(ftop+1)&7;return v;}
void fcom_set(double a,double b);
void fcomi_set(double a,double b);
u16 fsw_get(void); void fcw_set(u16 w);
s64 fround(double v);
void fxam(void);
// --- calls
typedef void (*fn_t)(void);
void CALLI(u32 a);
void unimpl(u32 addr,const char* what);
#define TRAP(a,w) unimpl(a,w)
extern fn_t ftab[];
void rt_init(void);
void guest_run(u32 entry);
