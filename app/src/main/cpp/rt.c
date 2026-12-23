#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
u8* M;
u32 eax,ecx,edx,ebx,esi,edi,ebp,esp,fsbase,gdf;
u32 cc_op,cc_sz=32,cc_a,cc_b,cc_r,cc_c;
double fst[8]; int ftop; u16 ffsw,ffcw=0x37f; int fsingle=0;
static inline u32 par(u32 v){v&=0xff;v^=v>>4;v^=v>>2;v^=v>>1;return (~v)&1;}
u32 fl_cf(void){u32 m=MSK(cc_sz);switch(cc_op){
 case CC_ADD:return (cc_r&m)<(cc_a&m);
 case CC_SUB:return (cc_a&m)<(cc_b&m);
 case CC_INC:case CC_DEC:return cc_c;
 case CC_FLAGS:return cc_r&1; default:return 0;}}
u32 fl_zf(void){if(cc_op==CC_FLAGS)return (cc_r>>6)&1;return (cc_r&MSK(cc_sz))==0;}
u32 fl_sf(void){if(cc_op==CC_FLAGS)return (cc_r>>7)&1;return (cc_r&SGN(cc_sz))!=0;}
u32 fl_pf(void){if(cc_op==CC_FLAGS)return (cc_r>>2)&1;return par(cc_r);}
u32 fl_of(void){u32 s=SGN(cc_sz);switch(cc_op){
 case CC_ADD:return ((cc_a^cc_r)&(cc_b^cc_r)&s)!=0;
 case CC_SUB:return ((cc_a^cc_b)&(cc_a^cc_r)&s)!=0;
 case CC_INC:return (cc_r&MSK(cc_sz))==s;
 case CC_DEC:return (cc_r&MSK(cc_sz))==s-1;
 case CC_FLAGS:return (cc_r>>11)&1; default:return 0;}}
static u32 fl_af(void){switch(cc_op){case CC_ADD:case CC_SUB:return ((cc_a^cc_b^cc_r)>>4)&1;case CC_FLAGS:return (cc_r>>4)&1;default:return 0;}}
u32 fl_pack(void){return fl_cf()|2|(fl_pf()<<2)|(fl_af()<<4)|(fl_zf()<<6)|(fl_sf()<<7)|(gdf<<10)|(fl_of()<<11)|0x200;}
void fl_unpack(u32 f){cc_op=CC_FLAGS;cc_sz=32;cc_r=f&0x8d5;gdf=(f>>10)&1;}
u32 fl_cond(int cc){u32 r;switch(cc>>1){
 case 0:r=fl_of();break; case 1:r=fl_cf();break; case 2:r=fl_zf();break;
 case 3:r=fl_cf()|fl_zf();break; case 4:r=fl_sf();break; case 5:r=fl_pf();break;
 case 6:r=fl_sf()!=fl_of();break; default:r=fl_zf()|(fl_sf()!=fl_of());break;}
 return (cc&1)?!r:r;}
static void setf(u32 sz,u32 r,u32 cf,u32 of,u32 af){
 u32 m=MSK(sz);r&=m;
 u32 f=cf|(par(r)<<2)|(af<<4)|((r==0)<<6)|(((r>>(sz-1))&1)<<7)|(of<<11);
 cc_op=CC_FLAGS;cc_sz=32;cc_r=f;}
u32 op_adc(u32 sz,u32 a,u32 b,u32 c){u32 m=MSK(sz);a&=m;b&=m;u64 t=(u64)a+b+c;u32 r=(u32)t&m;
 setf(sz,r,(t>>sz)&1,((a^r)&(b^r)&SGN(sz))!=0,((a^b^r)>>4)&1);return r;}
u32 op_sbb(u32 sz,u32 a,u32 b,u32 c){u32 m=MSK(sz);a&=m;b&=m;u64 t=(u64)a-b-c;u32 r=(u32)t&m;
 setf(sz,r,((u64)b+c)>a,((a^b)&(a^r)&SGN(sz))!=0,((a^b^r)>>4)&1);return r;}
u32 op_shl(u32 sz,u32 a,u32 n){n&=31;u32 m=MSK(sz);a&=m;if(!n)return a;
 u64 t=(u64)a<<n;u32 r=(u32)t&m;u32 cf=n<=sz?(u32)((t>>sz)&1):0;
 setf(sz,r,cf,(((r>>(sz-1))&1)^cf),0);return r;}
u32 op_shr(u32 sz,u32 a,u32 n){n&=31;u32 m=MSK(sz);a&=m;if(!n)return a;
 u32 r=n>=32?0:a>>n;u32 cf=n<=sz?(a>>(n-1))&1:0;
 setf(sz,r,cf,(a>>(sz-1))&1,0);return r;}
u32 op_sar(u32 sz,u32 a,u32 n){n&=31;u32 m=MSK(sz);a&=m;if(!n)return a;
 s32 sa=sz==32?(s32)a:sz==16?(s16)a:(s8)a;u32 r=(u32)(sa>>n)&m;u32 cf=(u32)(sa>>(n-1))&1;
 setf(sz,r,cf,0,0);return r;}
static u32 keepzspf(u32 cf,u32 of){u32 f=fl_pack();f&=~(1u|0x800);f|=cf|(of<<11);fl_unpack(f);return 0;}
u32 op_rol(u32 sz,u32 a,u32 n){u32 m=MSK(sz);a&=m;if(!(n&31))return a;u32 k=n%sz;u32 r=k?((a<<k)|(a>>(sz-k)))&m:a;
 keepzspf(r&1,((r>>(sz-1))&1)^(r&1));return r;}
u32 op_ror(u32 sz,u32 a,u32 n){u32 m=MSK(sz);a&=m;if(!(n&31))return a;u32 k=n%sz;u32 r=k?((a>>k)|(a<<(sz-k)))&m:a;
 keepzspf((r>>(sz-1))&1,((r>>(sz-1))^(r>>(sz-2)))&1);return r;}
u32 op_rcl(u32 sz,u32 a,u32 n){u32 m=MSK(sz);a&=m;n&=31;if(sz<32)n%=(sz+1);u32 c=fl_cf();
 for(u32 i=0;i<n;i++){u32 t=(a>>(sz-1))&1;a=((a<<1)|c)&m;c=t;}
 keepzspf(c,((a>>(sz-1))&1)^c);return a;}
u32 op_rcr(u32 sz,u32 a,u32 n){u32 m=MSK(sz);a&=m;n&=31;if(sz<32)n%=(sz+1);u32 c=fl_cf();
 u32 of=((a>>(sz-1))&1)^c;
 for(u32 i=0;i<n;i++){u32 t=a&1;a=(a>>1)|(c<<(sz-1));c=t;}
 keepzspf(c,of);return a;}
u32 op_shld(u32 sz,u32 a,u32 b,u32 n){n&=31;if(!n)return a;u32 m=MSK(sz);a&=m;b&=m;
 u64 t=((u64)a<<32|b);t<<=n;u32 r=(u32)(t>>32)&m;if(sz==16){u32 v=(a<<16|b);v<<=n;r=(v>>16)&m;}
 u32 cf=(a>>(sz-n))&1;setf(sz,r,cf,((r^a)>>(sz-1))&1,0);return r;}
u32 op_shrd(u32 sz,u32 a,u32 b,u32 n){n&=31;if(!n)return a;u32 m=MSK(sz);a&=m;b&=m;
 u32 r;if(sz==32)r=(u32)((((u64)b<<32)|a)>>n);else r=((a|(b<<16))>>n)&m;
 u32 cf=(a>>(n-1))&1;setf(sz,r,cf,((r^a)>>(sz-1))&1,0);return r;}
void op_mul(u32 sz,u32 a){u32 cf;
 if(sz==8){u32 r=(eax&0xff)*(a&0xff);eax=(eax&0xffff0000)|r;cf=(r>>8)!=0;}
 else if(sz==16){u32 r=(eax&0xffff)*(a&0xffff);eax=(eax&0xffff0000)|(r&0xffff);edx=(edx&0xffff0000)|(r>>16);cf=(r>>16)!=0;}
 else{u64 r=(u64)eax*a;eax=(u32)r;edx=(u32)(r>>32);cf=edx!=0;}
 setf(32,0,cf,cf,0);}
void op_imul1(u32 sz,u32 a){u32 cf;
 if(sz==8){s32 r=(s8)eax*(s8)a;eax=(eax&0xffff0000)|(r&0xffff);cf=r!=(s8)r;}
 else if(sz==16){s32 r=(s16)eax*(s16)a;eax=(eax&0xffff0000)|(r&0xffff);edx=(edx&0xffff0000)|((r>>16)&0xffff);cf=r!=(s16)r;}
 else{s64 r=(s64)(s32)eax*(s32)a;eax=(u32)r;edx=(u32)(r>>32);cf=r!=(s32)r;}
 setf(32,0,cf,cf,0);}
u32 op_imul2(u32 sz,u32 a,u32 b){s64 r;u32 res,cf;
 if(sz==16){r=(s64)(s16)a*(s16)b;res=(u32)r&0xffff;cf=r!=(s16)r;}
 else{r=(s64)(s32)a*(s32)b;res=(u32)r;cf=r!=(s32)r;}
 setf(32,0,cf,cf,0);return res;}
void op_div(u32 sz,u32 a){
 if(sz==8){u32 n=eax&0xffff,d=a&0xff;if(!d)unimpl(0,"div0");u32 q=n/d,r=n%d;eax=(eax&0xffff0000)|(r<<8)|(q&0xff);}
 else if(sz==16){u32 n=((edx&0xffff)<<16)|(eax&0xffff),d=a&0xffff;if(!d)unimpl(0,"div0");u32 q=n/d,r=n%d;eax=(eax&0xffff0000)|(q&0xffff);edx=(edx&0xffff0000)|(r&0xffff);}
 else{u64 n=((u64)edx<<32)|eax;if(!a)unimpl(0,"div0");u64 q=n/a;eax=(u32)q;edx=(u32)(n%a);}}
void op_idiv(u32 sz,u32 a){
 if(sz==8){s32 n=(s16)eax,d=(s8)a;if(!d)unimpl(0,"idiv0");s32 q=n/d,r=n%d;eax=(eax&0xffff0000)|((r&0xff)<<8)|(q&0xff);}
 else if(sz==16){s32 n=(s32)(((edx&0xffff)<<16)|(eax&0xffff)),d=(s16)a;if(!d)unimpl(0,"idiv0");s32 q=n/d,r=n%d;eax=(eax&0xffff0000)|(q&0xffff);edx=(edx&0xffff0000)|(r&0xffff);}
 else{s64 n=(s64)(((u64)edx<<32)|eax);s32 d=(s32)a;if(!d)unimpl(0,"idiv0");s64 q=n/d;s64 r=n%d;eax=(u32)q;edx=(u32)r;}}
u32 op_bsf(u32 a,u32 old){if(!a){setf(32,0,0,0,0);return old;}setf(32,1,0,0,0);return __builtin_ctz(a);}
u32 op_bsr(u32 a,u32 old){if(!a){setf(32,0,0,0,0);return old;}setf(32,1,0,0,0);return 31-__builtin_clz(a);}
u32 op_bt(u32 a,u32 n,int mode,u32* out){n&=31;u32 cf=(a>>n)&1;u32 f=fl_pack();f=(f&~1u)|cf;fl_unpack(f);
 u32 r=a;if(mode==1)r|=1u<<n;else if(mode==2)r&=~(1u<<n);else if(mode==3)r^=1u<<n;*out=r;return cf;}
void op_movs(int sz,int rep){u32 n=rep?ecx:1;int d=gdf?-sz:sz;while(n--){
 if(sz==1)ST8(edi,LD8(esi));else if(sz==2)ST16(edi,LD16(esi));else ST32(edi,LD32(esi));esi+=d;edi+=d;}if(rep)ecx=0;}
void op_stos(int sz,int rep){u32 n=rep?ecx:1;int d=gdf?-sz:sz;while(n--){
 if(sz==1)ST8(edi,eax);else if(sz==2)ST16(edi,eax);else ST32(edi,eax);edi+=d;}if(rep)ecx=0;}
void op_lods(int sz,int rep){u32 n=rep?ecx:1;int d=gdf?-sz:sz;while(n--){
 if(sz==1)eax=(eax&~0xffu)|LD8(esi);else if(sz==2)eax=(eax&0xffff0000)|LD16(esi);else eax=LD32(esi);esi+=d;}if(rep)ecx=0;}
static u32 ldsz(u32 a,int sz){return sz==1?LD8(a):sz==2?LD16(a):LD32(a);}
void op_cmps(int sz,int rep){/*rep: 1=repe 2=repne*/int d=gdf?-sz:sz;u32 n=rep?ecx:1;u32 a=0,b=0;int bits=sz*8;
 while(n){a=ldsz(esi,sz);b=ldsz(edi,sz);esi+=d;edi+=d;n--;SETCC(CC_SUB,bits,a,b,(a-b));if(rep==1&&a!=b)break;if(rep==2&&a==b)break;}
 if(rep)ecx=n;}
void op_scas(int sz,int rep){int d=gdf?-sz:sz;u32 n=rep?ecx:1;int bits=sz*8;u32 a=sz==1?eax&0xff:sz==2?eax&0xffff:eax;
 while(n){u32 b=ldsz(edi,sz);edi+=d;n--;SETCC(CC_SUB,bits,a,b,(a-b));if(rep==1&&a!=b)break;if(rep==2&&a==b)break;}
 if(rep)ecx=n;}
// x87
u16 fsw_get(void){return (ffsw&~0x3800)|((ftop&7)<<11);}
void fcw_set(u16 w){ffcw=w;fsingle=((w>>8)&3)==0;}
void fcom_set(double a,double b){u16 s=ffsw&~0x4500;
 if(a!=a||b!=b)s|=0x4500;else if(a>b);else if(a<b)s|=0x100;else s|=0x4000;ffsw=s;}
void fcomi_set(double a,double b){u32 f;if(a!=a||b!=b)f=0x45;else if(a>b)f=0;else if(a<b)f=1;else f=0x40;SETFL(f);}
s64 fround(double v){switch((ffcw>>10)&3){case 0:return (s64)nearbyint(v);case 1:return (s64)floor(v);case 2:return (s64)ceil(v);default:return (s64)trunc(v);}}
void fxam(void){u16 s=ffsw&~0x4700;double v=ST(0);if(v!=v)s|=0x100;else if(isinf(v))s|=0x500;else if(v==0)s|=0x4000;else s|=0x400;if(signbit(v))s|=0x200;ffsw=s;}
fn_t ftab[0xe0000];
void unimpl(u32 addr,const char* what){fprintf(stderr,"UNIMPL %s at %08x (eip approx)\n",what,addr);fflush(stderr);abort();}
double ld80(u32 a){u64 m=LD64(a);u16 se=LD16(a+8);int s=se>>15,e=se&0x7fff;if(!e&&!m)return s?-0.0:0.0;
 double v=ldexp((double)m,e-16383-63);return s?-v:v;}
void st80(u32 a,double v){u64 m=0;u16 se=0;if(v==0){se=signbit(v)?0x8000:0;}else if(isinf(v)){m=0x8000000000000000ull;se=0x7fff|(signbit(v)?0x8000:0);}
 else if(v!=v){m=0xc000000000000000ull;se=0x7fff;}else{int e;double f=frexp(fabs(v),&e);m=(u64)ldexp(f,64);se=(u16)(e-1+16383)|(signbit(v)?0x8000:0);}
 ST64(a,m);ST16(a+8,se);}
void PUSHAD(void){u32 t=esp;PUSH(eax);PUSH(ecx);PUSH(edx);PUSH(ebx);PUSH(t);PUSH(ebp);PUSH(esi);PUSH(edi);}
void POPAD(void){edi=LD32(esp);esp+=4;esi=LD32(esp);esp+=4;ebp=LD32(esp);esp+=4;esp+=4;ebx=LD32(esp);esp+=4;edx=LD32(esp);esp+=4;ecx=LD32(esp);esp+=4;eax=LD32(esp);esp+=4;}
// CPUID: report a plain 486/Pentium-class CPU w/o MMX/SSE/3DNow so the game takes the x87 paths
void do_cpuid(void){u32 f=eax;if(f==0){eax=1;ebx=0x756e6547;edx=0x49656e69;ecx=0x6c65746e;}
 else if(f==1){eax=0x00000521;ebx=0;ecx=0;edx=0x00000001;} else if(f==0x80000000u){eax=0;ebx=ecx=edx=0;} else {eax=ebx=ecx=edx=0;}}
#include <time.h>
void do_rdtsc(void){struct timespec ts;clock_gettime(CLOCK_MONOTONIC,&ts);u64 t=(u64)ts.tv_sec*1000000000ull+ts.tv_nsec;eax=(u32)t;edx=(u32)(t>>32);}
#include "hbx.h"
static jb_t jbs[64];static int njb;
jb_t* jb_slot(u32 gb){for(int i=0;i<njb;i++)if(jbs[i].gb==gb)return &jbs[i];if(njb==64){memmove(jbs,jbs+1,63*sizeof(jb_t));njb=63;}jbs[njb].gb=gb;return &jbs[njb++];}
void jb_save(u32 gb){ST32(gb,ebp);ST32(gb+4,ebx);ST32(gb+8,edi);ST32(gb+12,esi);ST32(gb+16,esp+4);ST32(gb+20,LD32(esp));ST32(gb+24,LD32(fsbase));ST32(gb+28,0xffffffffu);}
void host_longjmp(void){u32 gb=LD32(esp+4),val=LD32(esp+8);jb_t*j=0;for(int i=0;i<njb;i++)if(jbs[i].gb==gb)j=&jbs[i];
 if(!j){fprintf(stderr,"longjmp to unknown jmp_buf %08x\n",gb);abort();}
 ST32(fsbase,LD32(gb+24));ebp=LD32(gb);ebx=LD32(gb+4);edi=LD32(gb+8);esi=LD32(gb+12);esp=LD32(gb+16);eax=val?val:1;longjmp(j->env,1);}
