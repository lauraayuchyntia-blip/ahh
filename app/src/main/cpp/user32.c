// USER32/GDI32/misc shims (virtual 640x480 window)
#include "shim.h"
#include <stdarg.h>
#include <time.h>
u32 guest_call(u32 fn,int n,...){va_list ap;va_start(ap,n);u32 a[16];for(int i=0;i<n;i++)a[i]=va_arg(ap,u32);va_end(ap);
 for(int i=n-1;i>=0;i--)PUSH(a[i]);PUSH(0xdead0002u);CALLI(fn);return eax;}
#define VW 640
#define VH 480
typedef struct{char name[64];u32 wndproc;u32 style;}Cls;
static Cls cls[16];static int ncls;
typedef struct{u32 wndproc;u32 cls;int x,y,w,h;u32 style;u32 user;u32 exstyle;int used;u32 extra[8];}Win;
static Win win[16];
#define HW(i) (0x10000u+(i)*4)
static Win* W(u32 h){int i=(h-0x10000)/4;if(h<0x10000||i>=16||!win[i].used)return 0;return &win[i];}
// message queue
typedef struct{u32 hwnd,msg,w,l,t;}Msg;
static Msg q[256];static int qh,qt;
void win_push_msg(u32 msg,u32 w,u32 l){q[qt&255]=(Msg){HW(0),msg,w,l,0};qt++;}
int g_mouse_x=VW/2,g_mouse_y=VH/2,g_mouse_btn=0;
static u32 do_register(u32 p,int ex){int o=ex?4:0;Cls*c=&cls[ncls++];c->style=LD32(p+o);c->wndproc=LD32(p+o+4);
 u32 nm=LD32(p+o+36);if(nm<0x10000){sprintf(c->name,"#%u",nm);}else{strncpy(c->name,gstr(nm),63);}return 0xc000+ncls;}
API(USER32,RegisterClassA,1){return do_register(ARG(0),0);}
API(USER32,RegisterClassExA,1){return do_register(ARG(0),1);}
API(USER32,CreateWindowExA,12){u32 nm=ARG(1);int ci=-1;for(int i=0;i<ncls;i++)if(nm>0x10000&&!strcasecmp(cls[i].name,gstr(nm)))ci=i;
 int i;for(i=0;i<16;i++)if(!win[i].used)break;Win*w=&win[i];memset(w,0,sizeof*w);w->used=1;w->cls=ci;w->wndproc=ci>=0?cls[ci].wndproc:0;
 w->style=ARG(3);w->exstyle=ARG(0);w->x=ARG(4);w->y=ARG(5);w->w=ARG(6);w->h=ARG(7);
 if(g_trace)fprintf(stderr,"[CreateWindowEx class=%s title=%s %dx%d]\n",nm>0x10000?gstr(nm):"?",ARG(2)>0x10000?gstr(ARG(2)):"",w->w,w->h);
 u32 cs=gh_alloc(48,1);ST32(cs,ARG(11));ST32(cs+4,ARG(8)?0:0x400000);ST32(cs+20,w->h);ST32(cs+24,w->w);ST32(cs+28,w->y);ST32(cs+32,w->x);ST32(cs+36,w->style);
 u32 h=HW(i);
 if(w->wndproc){u32 r=guest_call(w->wndproc,4,h,0x81u,0u,cs);r=guest_call(w->wndproc,4,h,1u,0u,cs);}
 return h;}
API(USER32,DestroyWindow,1){Win*w=W(ARG(0));if(w)w->used=0;return 1;}
API(USER32,DefWindowProcA,4){u32 m=ARG(1);if(m==0x81)return 1;return 0;}
API(USER32,ShowWindow,2){return 0;}
API(USER32,GetClientRect,2){u32 p=ARG(1);ST32(p,0);ST32(p+4,0);ST32(p+8,VW);ST32(p+12,VH);return 1;}
API(USER32,ClientToScreen,2){return 1;}
API(USER32,AdjustWindowRect,3){return 1;}
API(USER32,SetWindowPos,7){return 1;}
API(USER32,GetWindowLongA,2){Win*w=W(ARG(0));int n=(int)ARG(1);if(!w)return 0;if(n==-4)return w->wndproc;if(n==-21)return w->user;if(n==-16)return w->style;if(n==-20)return w->exstyle;if(n>=0&&n<32)return w->extra[n/4];return 0;}
API(USER32,SetWindowLongA,3){Win*w=W(ARG(0));int n=(int)ARG(1);if(!w)return 0;u32 o=0;if(n==-4){o=w->wndproc;w->wndproc=ARG(2);}else if(n==-21){o=w->user;w->user=ARG(2);}else if(n==-16){o=w->style;w->style=ARG(2);}else if(n>=0&&n<32){o=w->extra[n/4];w->extra[n/4]=ARG(2);}return o;}
API(USER32,SetWindowTextA,2){return 1;}
API(USER32,EnableWindow,2){return 1;}
API(USER32,GetDlgCtrlID,1){return 0;}
API(USER32,FindWindowA,2){return 0;}
API(USER32,WindowFromPoint,2){return HW(0);}
API(USER32,SetCapture,1){return 0;} API(USER32,ReleaseCapture,0){return 1;}
API(USER32,GetCursorPos,1){u32 p=ARG(0);ST32(p,g_mouse_x);ST32(p+4,g_mouse_y);return 1;}
API(USER32,SetCursorPos,2){g_mouse_x=ARG(0);g_mouse_y=ARG(1);return 1;}
API(USER32,SetCursor,1){return 0;} API(USER32,LoadCursorA,2){return 0x7001;} API(USER32,LoadIconA,2){return 0x7002;}
API(USER32,GetSysColorBrush,1){return 0x7003;}
API(USER32,InvalidateRect,3){return 1;} API(USER32,BeginPaint,2){return 0x7004;} API(USER32,EndPaint,2){return 1;}
API(USER32,FillRect,3){return 1;} API(USER32,DrawTextA,5){return 0;}
API(USER32,MessageBeep,1){return 1;}
API(USER32,OpenClipboard,1){return 0;} API(USER32,GetClipboardData,1){return 0;} API(USER32,CloseClipboard,0){return 1;}
API(USER32,SetTimer,4){return 1;} API(USER32,KillTimer,2){return 1;}
API(USER32,PostMessageA,4){win_push_msg(ARG(1),ARG(2),ARG(3));return 1;}
API(USER32,SendMessageA,4){Win*w=W(ARG(0));if(!w||!w->wndproc)return 0;return guest_call(w->wndproc,4,ARG(0),ARG(1),ARG(2),ARG(3));}
extern void platform_pump(void);
API(USER32,PeekMessageA,5){platform_pump();if(qh==qt)return 0;Msg m=q[qh&255];u32 p=ARG(0);if(ARG(4)&1)qh++;
 ST32(p,m.hwnd);ST32(p+4,m.msg);ST32(p+8,m.w);ST32(p+12,m.l);ST32(p+16,m.t);ST32(p+20,g_mouse_x);ST32(p+24,g_mouse_y);return 1;}
API(USER32,TranslateMessage,1){return 0;}
API(USER32,DispatchMessageA,1){u32 p=ARG(0);Win*w=W(LD32(p));if(!w||!w->wndproc)return 0;return guest_call(w->wndproc,4,LD32(p),LD32(p+4),LD32(p+8),LD32(p+12));}
// GDI
STUB(GDI32,DeleteObject,1,1) STUB(GDI32,SetTextColor,2,0) STUB(GDI32,SetBkColor,2,0) STUB(GDI32,CreateSolidBrush,1,0x7005)
// registry: not persisted -> not found
STUB(ADVAPI32,RegCreateKeyA,3,2) STUB(ADVAPI32,RegCloseKey,1,0) STUB(ADVAPI32,RegSetValueExA,6,0)
STUB(ADVAPI32,RegQueryValueExA,6,2) STUB(ADVAPI32,RegOpenKeyA,3,2) STUB(ADVAPI32,RegOpenKeyExA,5,2)
STUB(SHELL32,ShellExecuteA,6,33)
STUB(OLE32,CLSIDFromString,2,0) STUB(OLE32,CoUninitialize,0,0) STUB(OLE32,CoInitialize,1,0)
 
STUB(WS2_32,ord0,3,0xffffffff) STUB(WS2_32,ord1,1,0) STUB(WS2_32,ord2,1,0) STUB(WS2_32,ord3,3,0xffffffff) STUB(WS2_32,ord4,1,0)
STUB(WS2_32,ord5,2,0) STUB(WS2_32,ord6,3,0xffffffff) STUB(WS2_32,ord7,1,0) STUB(WS2_32,ord8,4,0xffffffff) STUB(WS2_32,ord9,4,0xffffffff)
STUB(WS2_32,ord10,0,10093) STUB(WS2_32,ord11,2,10091) STUB(WS2_32,ord12,0,0) STUB(WS2_32,ord13,2,0)
// BASS (stubbed; audio later)
STUB(BASS,BASS_SetConfig,2,1) STUB(BASS,BASS_Init,5,1) STUB(BASS,BASS_Free,0,1) STUB(BASS,BASS_Stop,0,1) STUB(BASS,BASS_Start,0,1)
STUB(BASS,BASS_ErrorGetCode,0,0)
