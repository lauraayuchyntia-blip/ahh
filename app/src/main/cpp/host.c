#define _GNU_SOURCE
// Host: loader + Win32 shim (headless first)
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>
#include <ctype.h>
#define ARENA_SIZE 0x60000000u
#define IMG_BASE 0x400000u
#define STACK_TOP 0x0A200000u
#define TIB_ADDR 0x00200000u
#define HEAP_BASE 0x10000000u
#define VA_BASE   0x30000000u
extern const struct {u32 slot;const char*name;fn_t f;} imp_tab[]; extern const int imp_count;
void ftab_init(void);
int g_trace=0; const char* g_root="."; 
static u32 heap_ptr=HEAP_BASE, va_ptr=VA_BASE;
#define ARG(n) LD32(esp+4+4*(n))
#define API(dll,name,n) static u32 name##_impl(void); void imp_##dll##_##name(void){u32 r=name##_impl();eax=r;esp+=4+4*(n);} static u32 name##_impl(void)
// ---- guest heap (size-header allocator w/ free lists)
static u32 freel[40];
static int cls(u32 n){int c=4;while((1u<<c)<n+16)c++;return c;}
u32 gh_alloc(u32 n,int zero){int c=cls(n);u32 p;
 if(freel[c]){p=freel[c];freel[c]=LD32(p);}else{p=heap_ptr;heap_ptr+=1u<<c;if(heap_ptr>=VA_BASE){fprintf(stderr,"guest heap exhausted\n");abort();}}
 ST32(p,c);ST32(p+4,n);if(zero)memset(M+p+16,0,n);return p+16;}
void gh_free(u32 q){if(!q)return;u32 p=q-16;int c=LD32(p);ST32(p,freel[c]);freel[c]=p;}
u32 gh_size(u32 q){return LD32(q-12);}
static u32 last_error=0;
// ---- files
#define MAXH 256
static struct {int fd;char kind;DIR*d;char pat[260];} H[MAXH];
static u32 newh(int fd,char kind){for(int i=4;i<MAXH;i++)if(!H[i].fd&&!H[i].kind){H[i].fd=fd;H[i].kind=kind;return 0x100+i*4;}return 0xffffffffu;}
static int hidx(u32 h){return (h-0x100)/4;}
void conv_path(const char*in,char*out){ // win -> host path, case-insensitive resolve
 char tmp[1024];int k=0;const char*p=in;
 if(p[0]&&p[1]==':')p+=2;
 // strip install-dir prefix
 snprintf(tmp,sizeof tmp,"%s/%s",g_root,p[0]=='\\'||p[0]=='/'?p+1:p);
 for(char*q=tmp;*q;q++)if(*q=='\\')*q='/';
 // case-insensitive fix per component
 char cur[1024];strcpy(cur,g_root);size_t rl=strlen(g_root);char*rest=tmp+rl+1;
 if(strncmp(tmp,g_root,rl)!=0){strcpy(out,tmp);return;}
 while(*rest){char*sl=strchr(rest,'/');char comp[256];size_t L=sl?(size_t)(sl-rest):strlen(rest);if(L>255)L=255;memcpy(comp,rest,L);comp[L]=0;
  if(!L){rest=sl?sl+1:rest+L;continue;}
  DIR*d=opendir(cur);int found=0;if(d){struct dirent*e;while((e=readdir(d))){if(!strcasecmp(e->d_name,comp)){strcat(cur,"/");strcat(cur,e->d_name);found=1;break;}}closedir(d);}
  if(!found){strcat(cur,"/");strcat(cur,comp);}
  rest=sl?sl+1:rest+L;}
 strcpy(out,cur);}
static const char* gstr(u32 a){return (const char*)(M+a);}
// ---- KERNEL32
API(KERNEL32,GetTickCount,0){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (u32)(t.tv_sec*1000+t.tv_nsec/1000000);}
API(KERNEL32,GetModuleHandleA,1){return ARG(0)?0:IMG_BASE;}
API(KERNEL32,GetVersionExA,1){u32 p=ARG(0);ST32(p+4,5);ST32(p+8,1);ST32(p+12,2600);ST32(p+16,2);ST8(p+20,0);return 1;}
API(KERNEL32,GetStartupInfoA,1){u32 p=ARG(0);memset(M+p,0,68);ST32(p,68);return 0;}
static u32 cmdline_addr;
API(KERNEL32,GetCommandLineA,0){return cmdline_addr;}
API(KERNEL32,ExitProcess,1){fflush(stdout);fprintf(stderr,"[ExitProcess %u]\n",ARG(0));exit(ARG(0));return 0;}
API(KERNEL32,TerminateProcess,2){fprintf(stderr,"[TerminateProcess]\n");exit(ARG(1));return 0;}
API(KERNEL32,GetCurrentProcess,0){return 0xffffffffu;}
API(KERNEL32,GetCurrentProcessId,0){return 1000;}
API(KERNEL32,GetCurrentThreadId,0){return 1001;}
API(KERNEL32,GetLastError,0){return last_error;}
API(KERNEL32,SetLastError,1){last_error=ARG(0);return 0;}
API(KERNEL32,GetProcessHeap,0){return 0x00080000;}
API(KERNEL32,HeapCreate,3){return 0x00080000;}
API(KERNEL32,HeapDestroy,1){return 1;}
API(KERNEL32,HeapValidate,3){return 1;}
API(KERNEL32,HeapAlloc,3){return gh_alloc(ARG(2),ARG(1)&8);}
API(KERNEL32,HeapFree,3){gh_free(ARG(2));return 1;}
API(KERNEL32,HeapSize,3){return gh_size(ARG(2));}
API(KERNEL32,HeapReAlloc,4){u32 o=ARG(2),n=ARG(3);u32 q=gh_alloc(n,ARG(1)&8);if(o){u32 s=gh_size(o);memcpy(M+q,M+o,s<n?s:n);gh_free(o);}return q;}
API(KERNEL32,GlobalAlloc,2){return gh_alloc(ARG(1),ARG(0)&0x40);}
API(KERNEL32,GlobalFree,1){gh_free(ARG(0));return 0;}
API(KERNEL32,GlobalLock,1){return ARG(0);}
API(KERNEL32,GlobalUnlock,1){return 1;}
API(KERNEL32,VirtualAlloc,4){u32 a=ARG(0),n=(ARG(1)+0xfff)&~0xfffu;if(a)return a;u32 p=va_ptr;va_ptr+=n;if(va_ptr>=ARENA_SIZE){fprintf(stderr,"VA exhausted\n");abort();}return p;}
API(KERNEL32,VirtualFree,3){return 1;}
API(KERNEL32,VirtualProtect,4){if(ARG(3))ST32(ARG(3),0x40);return 1;}
API(KERNEL32,VirtualQuery,3){u32 p=ARG(1);memset(M+p,0,28);ST32(p,ARG(0)&~0xfffu);ST32(p+12,0x1000);ST32(p+16,0x1000);ST32(p+20,0x40);return 28;}
API(KERNEL32,IsBadWritePtr,2){return 0;} API(KERNEL32,IsBadReadPtr,2){return 0;} API(KERNEL32,IsBadCodePtr,1){return 0;}
API(KERNEL32,GetSystemInfo,1){u32 p=ARG(0);memset(M+p,0,36);ST32(p+4,0x1000);ST32(p+8,0x10000);ST32(p+12,0x7ffeffff);ST32(p+20,1);ST32(p+24,586);ST32(p+28,0x10000);return 0;}
API(KERNEL32,QueryPerformanceCounter,1){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);u64 v=(u64)t.tv_sec*1000000000ull+t.tv_nsec;ST64(ARG(0),v);return 1;}
API(KERNEL32,GetSystemTimeAsFileTime,1){struct timespec t;clock_gettime(CLOCK_REALTIME,&t);u64 v=((u64)t.tv_sec+11644473600ull)*10000000ull+t.tv_nsec/100;ST64(ARG(0),v);return 0;}
API(KERNEL32,Sleep,1){usleep(ARG(0)*1000);return 0;}
API(KERNEL32,SetUnhandledExceptionFilter,1){return 0;} API(KERNEL32,UnhandledExceptionFilter,1){return 0;}
API(KERNEL32,SetErrorMode,1){return 0;} API(KERNEL32,IsProcessorFeaturePresent,1){return 0;}
API(KERNEL32,RtlUnwind,4){return 0;}
API(KERNEL32,RaiseException,4){fprintf(stderr,"RaiseException %x\n",ARG(0));abort();return 0;}
static u32 tls[64];static int ntls=0;
API(KERNEL32,TlsAlloc,0){return ntls++;} API(KERNEL32,TlsFree,1){return 1;}
API(KERNEL32,TlsSetValue,2){tls[ARG(0)&63]=ARG(1);return 1;} API(KERNEL32,TlsGetValue,1){return tls[ARG(0)&63];}
API(KERNEL32,GetStdHandle,1){return ARG(0);} API(KERNEL32,SetStdHandle,2){return 1;}
API(KERNEL32,SetHandleCount,1){return ARG(0);}
API(KERNEL32,GetFileType,1){return ARG(0)>=0xfffffff4u?2:1;}
static u32 envA,envW;
API(KERNEL32,GetEnvironmentStrings,0){return envA;} API(KERNEL32,FreeEnvironmentStringsA,1){return 1;}
API(KERNEL32,GetEnvironmentStringsW,0){return envW;} API(KERNEL32,FreeEnvironmentStringsW,1){return 1;}
API(KERNEL32,InitializeCriticalSection,1){return 0;} API(KERNEL32,DeleteCriticalSection,1){return 0;}
API(KERNEL32,EnterCriticalSection,1){return 0;} API(KERNEL32,LeaveCriticalSection,1){return 0;}
API(KERNEL32,GetACP,0){return 1252;} API(KERNEL32,GetOEMCP,0){return 437;}
API(KERNEL32,GetCPInfo,2){u32 p=ARG(1);memset(M+p,0,20);ST32(p,1);ST8(p+4,'?');return 1;}
API(KERNEL32,GetLocaleInfoA,4){u32 b=ARG(2);if(ARG(3)>0)ST8(b,0);return 1;}
API(KERNEL32,GetWindowsDirectoryA,2){strcpy((char*)M+ARG(0),"C:\\WINDOWS");return 10;}
API(KERNEL32,GetModuleFileNameA,3){const char*s="C:\\HamsterBall\\hamsterball.exe";strcpy((char*)M+ARG(1),s);return strlen(s);}
API(KERNEL32,MultiByteToWideChar,6){u32 src=ARG(2);int n=(int)ARG(3);u32 dst=ARG(4);int cap=ARG(5);if(n<0)n=strlen(gstr(src))+1;if(!cap)return n;for(int i=0;i<n&&i<cap;i++)ST16(dst+2*i,LD8(src+i));return n;}
API(KERNEL32,WideCharToMultiByte,8){u32 src=ARG(2);int n=(int)ARG(3);u32 dst=ARG(4);int cap=ARG(5);if(n<0){n=0;while(LD16(src+2*n))n++;n++;}if(!cap)return n;for(int i=0;i<n&&i<cap;i++)ST8(dst+i,LD16(src+2*i));return n;}
API(KERNEL32,GetStringTypeA,5){u32 s=ARG(2);int n=ARG(3);u32 o=ARG(4);if(n<0)n=strlen(gstr(s))+1;for(int i=0;i<n;i++){int c=LD8(s+i);u16 t=0;if(isupper(c))t|=1;if(islower(c))t|=2;if(isdigit(c))t|=4;if(isspace(c))t|=8;if(ispunct(c))t|=0x10;if(iscntrl(c))t|=0x20;if(isxdigit(c))t|=0x80;if(isalpha(c))t|=0x100;ST16(o+2*i,t);}return 1;}
API(KERNEL32,GetStringTypeW,4){u32 s=ARG(1);int n=ARG(2);u32 o=ARG(3);if(n<0){n=0;while(LD16(s+2*n))n++;n++;}for(int i=0;i<n;i++){int c=LD16(s+2*i);u16 t=0;if(c<128){if(isupper(c))t|=1;if(islower(c))t|=2;if(isdigit(c))t|=4;if(isspace(c))t|=8;if(ispunct(c))t|=0x10;if(iscntrl(c))t|=0x20;if(isxdigit(c))t|=0x80;if(isalpha(c))t|=0x100;}ST16(o+2*i,t);}return 1;}
API(KERNEL32,LCMapStringA,6){u32 s=ARG(2);int n=ARG(3);u32 d=ARG(4);int cap=ARG(5);if(n<0)n=strlen(gstr(s))+1;if(!cap)return n;for(int i=0;i<n&&i<cap;i++){int c=LD8(s+i);if(ARG(1)&0x200)c=toupper(c);else if(ARG(1)&0x100)c=tolower(c);ST8(d+i,c);}return n;}
API(KERNEL32,LCMapStringW,6){u32 s=ARG(2);int n=ARG(3);u32 d=ARG(4);int cap=ARG(5);if(n<0){n=0;while(LD16(s+2*n))n++;n++;}if(!cap)return n;for(int i=0;i<n&&i<cap;i++){int c=LD16(s+2*i);if(c<128){if(ARG(1)&0x200)c=toupper(c);else if(ARG(1)&0x100)c=tolower(c);}ST16(d+2*i,c);}return n;}
API(KERNEL32,LoadLibraryA,1){const char*n=gstr(ARG(0));if(g_trace)fprintf(stderr,"[LoadLibrary %s]\n",n);return (!strcasecmp(n,"user32.dll")||!strcasecmp(n,"kernel32.dll"))?0x7e000000u:0;} API(KERNEL32,FreeLibrary,1){return 1;}
API(KERNEL32,GetProcAddress,2){const char*n=gstr(ARG(1));if(ARG(1)<0x10000)return 0;for(int i=0;i<imp_count;i++){const char*b=strchr(imp_tab[i].name,'!');if(b&&!strcmp(b+1,n)&&imp_tab[i].f)return 0xF0000000u+4*i;}if(g_trace)fprintf(stderr,"[GetProcAddress %s -> 0]\n",n);return 0;}
API(USER32,MessageBoxA,4){fprintf(stderr,"[MessageBox] %s | %s\n",gstr(ARG(2)),gstr(ARG(1)));return 1;}
// files
API(KERNEL32,CreateFileA,7){char p[1100];conv_path(gstr(ARG(0)),p);u32 acc=ARG(1),disp=ARG(4);int fl=0;
 if(acc&0x40000000)fl=(acc&0x80000000)?O_RDWR:O_WRONLY;else fl=O_RDONLY;
 if(disp==1)fl|=O_CREAT|O_EXCL;else if(disp==2)fl|=O_CREAT|O_TRUNC;else if(disp==4)fl|=O_CREAT;else if(disp==5)fl|=O_TRUNC;
 int fd=open(p,fl,0644);if(g_trace)fprintf(stderr,"[CreateFile %s -> %d]\n",p,fd);if(fd<0){last_error=errno==ENOENT?2:5;return 0xffffffffu;}return newh(fd,'f');}
API(KERNEL32,CreateFileW,7){last_error=2;return 0xffffffffu;}
API(KERNEL32,ReadFile,5){int i=hidx(ARG(0));ssize_t n=read(H[i].fd,M+ARG(1),ARG(2));if(n<0)n=0;if(ARG(3))ST32(ARG(3),n);return 1;}
API(KERNEL32,WriteFile,5){u32 h=ARG(0);if(h>=0xfffffff4u){fwrite(M+ARG(1),1,ARG(2),stderr);if(ARG(3))ST32(ARG(3),ARG(2));return 1;}
 int i=hidx(h);ssize_t n=write(H[i].fd,M+ARG(1),ARG(2));if(n<0)n=0;if(ARG(3))ST32(ARG(3),n);return 1;}
API(KERNEL32,CloseHandle,1){int i=hidx(ARG(0));if(i>=4&&i<MAXH&&H[i].kind){if(H[i].kind=='f')close(H[i].fd);H[i].fd=0;H[i].kind=0;}return 1;}
API(KERNEL32,GetFileSize,2){int i=hidx(ARG(0));struct stat st;fstat(H[i].fd,&st);if(ARG(1))ST32(ARG(1),0);return (u32)st.st_size;}
API(KERNEL32,SetFilePointer,4){int i=hidx(ARG(0));int m=ARG(3);off_t o=lseek(H[i].fd,(s32)ARG(1),m==0?SEEK_SET:m==1?SEEK_CUR:SEEK_END);return (u32)o;}
API(KERNEL32,SetEndOfFile,1){int i=hidx(ARG(0));off_t o=lseek(H[i].fd,0,SEEK_CUR);ftruncate(H[i].fd,o);return 1;}
API(KERNEL32,FlushFileBuffers,1){return 1;}
API(KERNEL32,GetFileAttributesA,1){char p[1100];conv_path(gstr(ARG(0)),p);struct stat st;if(g_trace)fprintf(stderr,"[GetFileAttr %s -> %s]\n",gstr(ARG(0)),p);if(stat(p,&st))return 0xffffffffu;return S_ISDIR(st.st_mode)?0x10:0x80;}
API(KERNEL32,DeleteFileA,1){char p[1100];conv_path(gstr(ARG(0)),p);return unlink(p)==0;}
API(KERNEL32,CreateDirectoryA,2){char p[1100];conv_path(gstr(ARG(0)),p);return mkdir(p,0755)==0;}
#include <fnmatch.h>
#include <sys/stat.h>
API(KERNEL32,FindFirstFileA,2){char p[1100];conv_path(gstr(ARG(0)),p);u32 out=ARG(1);
 char dir[1100],pat[300];char*sl=strrchr(p,'/');if(sl){memcpy(dir,p,sl-p);dir[sl-p]=0;strcpy(pat,sl+1);}else{strcpy(dir,".");strcpy(pat,p);}
 const char*found=0;char fname[300];struct stat st;
 DIR*d=opendir(dir);if(d){struct dirent*e;char best[300]="";while((e=readdir(d))){if(!fnmatch(pat,e->d_name,FNM_CASEFOLD)){if(!best[0]||strcmp(e->d_name,best)<0)strcpy(best,e->d_name);}}closedir(d);if(best[0]){strcpy(fname,best);found=fname;}}
 if(g_trace)fprintf(stderr,"[FindFirstFile %s -> %s]\n",p,found?found:"(none)");
 if(!found){last_error=2;return 0xffffffffu;}
 char full[1500];snprintf(full,sizeof full,"%s/%s",dir,fname);stat(full,&st);
 memset(M+out,0,320);ST32(out,S_ISDIR(st.st_mode)?0x10:0x80);ST32(out+32,(u32)st.st_size);strncpy((char*)M+out+44,fname,259);
 return newh(-1,'d');}
API(KERNEL32,FindClose,1){int i=hidx(ARG(0));if(i>=4&&i<MAXH){H[i].fd=0;H[i].kind=0;}return 1;}
API(KERNEL32,CreateFileMappingA,6){int i=hidx(ARG(0));if(ARG(0)==0xffffffffu)return 0;int fd=H[i].fd;return newh(dup(fd),'m');}
API(KERNEL32,MapViewOfFile,5){int i=hidx(ARG(0));struct stat st;fstat(H[i].fd,&st);u32 n=(u32)st.st_size;u32 p=gh_alloc(n?n:1,0);lseek(H[i].fd,0,SEEK_SET);ssize_t r=read(H[i].fd,M+p,n);(void)r;return p;}
API(KERNEL32,UnmapViewOfFile,1){gh_free(ARG(0));return 1;}
API(KERNEL32,FindResourceA,3){return 0;} API(KERNEL32,LoadResource,2){return 0;} API(KERNEL32,LockResource,1){return 0;} API(KERNEL32,SizeofResource,2){return 0;} API(KERNEL32,FreeResource,1){return 0;}
// ---- loader
void rt_init(void){
 M=mmap(NULL,ARENA_SIZE,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
 if(M==MAP_FAILED){perror("mmap");exit(1);}
 ftab_init();
}
int rt_load_image(const char*dump,u32 size){FILE*f=fopen(dump,"rb");if(!f){perror(dump);return -1;}
 size_t n=fread(M+IMG_BASE,1,size,f);fclose(f);return n==size?0:-1;}
static void trace_hook(const char*name){if(g_trace)fprintf(stderr,"[api %s esp=%08x]\n",name,esp);}
typedef struct{u32(*fn)(void);int nargs;const char*name;}Dyn;
static Dyn dyn[4096];static int ndyn;
u32 host_register(u32(*fn)(void),int nargs,const char*name){dyn[ndyn]=(Dyn){fn,nargs,name};return 0xF0100000u+4*ndyn++;}
void host_thunk(u32 a){if(a>=0xF0100000u){int k=(a-0xF0100000u)>>2;Dyn*d=&dyn[k];if(g_trace)fprintf(stderr,"[com %s]\n",d->name);u32 r=d->fn();eax=r;esp+=4+4*d->nargs;return;}
 int idx=(a-0xF0000000u)>>2;if(idx<0||idx>=imp_count){fprintf(stderr,"bad thunk %08x\n",a);abort();}
 if(!imp_tab[idx].f){fprintf(stderr,"UNIMPLEMENTED IMPORT %s (ret=%08x)\n",imp_tab[idx].name,LD32(esp));abort();}
 if(g_trace)trace_hook(imp_tab[idx].name);
 imp_tab[idx].f();}
void CALLI(u32 a){if(a>=0xF0000000u){host_thunk(a);return;}
 if(a<0x401000u||a>=0x4de000u){fprintf(stderr,"CALLI to non-code %08x (ret=%08x)\n",a,LD32(esp));abort();}
 fn_t f=ftab[a-0x401000u];if(!f){fprintf(stderr,"CALLI to unknown function %08x (ret=%08x)\n",a,LD32(esp));abort();}f();}
void guest_run(u32 entry){
 for(int i=0;i<imp_count;i++)ST32(imp_tab[i].slot,0xF0000000u+4*i);
 // TIB
 fsbase=TIB_ADDR;ST32(fsbase,0xffffffffu);ST32(fsbase+4,STACK_TOP);ST32(fsbase+8,STACK_TOP-0x100000);ST32(fsbase+0x18,fsbase);ST32(fsbase+0x20,1000);ST32(fsbase+0x24,1001);ST32(fsbase+0x2c,fsbase+0x400);
 // strings
 u32 s=gh_alloc(64,1);strcpy((char*)M+s,"\"C:\\HamsterBall\\hamsterball.exe\"");cmdline_addr=s;
 envA=gh_alloc(64,1);strcpy((char*)M+envA,"HB=1");envW=gh_alloc(64,1);ST16(envW,'H');ST16(envW+2,'B');ST16(envW+4,'=');ST16(envW+6,'1');
 esp=STACK_TOP-16;PUSH(0xdead0000u);
 PUSH(0xdead0001u);CALLI(0x4d8e36);CALLI(entry);
 fprintf(stderr,"[entry returned eax=%08x]\n",eax);}
