#include "com.h"
int g_mouse_dx,g_mouse_dy;
static u32 di_qi(void){return 0x80004002;} // E_NOINTERFACE
static u32 ref_add(void){u32 o=THIS;ST32(o+4,LD32(o+4)+1);return LD32(o+4);}
static u32 ref_rel(void){u32 o=THIS;u32 r=LD32(o+4)-1;ST32(o+4,r);return r;}
static u32 dev_state(void){u32 buf=ARG(2),n=ARG(1);memset(M+buf,0,n);
 ST32(buf,g_mouse_dx);ST32(buf+4,g_mouse_dy);ST32(buf+8,0);
 for(int b=0;b<3;b++)ST8(buf+12+b,(g_mouse_btn>>b)&1?0x80:0);g_mouse_dx=g_mouse_dy=0;return 0;}
static u32 di_create(void){ // this,guid,ppDevice,punk
 extern const ComM DEVM[];u32 d=com_new("IDirectInputDevice8A",DEVM,32,0,0);ST32(ARG(2),d);return 0;}
const ComM DEVM[]={{"QueryInterface",3,di_qi},{"AddRef",1,ref_add},{"Release",1,ref_rel},{"GetCapabilities",2,0},{"EnumObjects",4,0},{"GetProperty",3,0},{"SetProperty",3,0},
 {"Acquire",1,0},{"Unacquire",1,0},{"GetDeviceState",3,dev_state},{"GetDeviceData",5,0},{"SetDataFormat",2,0},{"SetEventNotification",2,0},{"SetCooperativeLevel",3,0},
 {"GetObjectInfo",4,0},{"GetDeviceInfo",2,0},{"RunControlPanel",3,0},{"Initialize",4,0},{"CreateEffect",4,0},{"EnumEffects",4,0},{"GetEffectInfo",3,0},{"GetForceFeedbackState",2,0},
 {"SendForceFeedbackCommand",2,0},{"EnumCreatedEffectObjects",3,0},{"Escape",2,0},{"Poll",1,0},{"SendDeviceData",4,0},{"EnumEffectsInFile",4,0},{"WriteEffectToFile",4,0},{"BuildActionMap",4,0},{"SetActionMap",4,0},{"GetImageInfo",2,0}};
static const ComM DIM[]={{"QueryInterface",3,di_qi},{"AddRef",1,ref_add},{"Release",1,ref_rel},{"CreateDevice",4,di_create},{"EnumDevices",5,0},{"GetDeviceStatus",2,0},{"RunControlPanel",3,0},{"Initialize",3,0},{"FindDevice",4,0},{"EnumDevicesBySemantics",6,0},{"ConfigureDevices",5,0}};
void imp_DINPUT8_DirectInput8Create(void){u32 o=com_new("IDirectInput8A",DIM,11,0,0);ST32(ARG(3),o);eax=0;esp+=4+4*5;}
