#include "com.h"
typedef struct{const char*cls;u32 vtbl;}VT;static VT vts[32];static int nvt;
u32 com_new(const char*cls,const ComM*m,int n,u32 user,u32 user2){u32 vt=0;
 for(int i=0;i<nvt;i++)if(vts[i].cls==cls)vt=vts[i].vtbl;
 if(!vt){vt=gh_alloc(4*n,1);for(int i=0;i<n;i++){char*nm=malloc(96);snprintf(nm,96,"%s::%s",cls,m[i].name);
   extern u32 com_stub(void);u32(*f)(void)=m[i].fn?m[i].fn:com_stub;ST32(vt+4*i,host_register(f,m[i].nargs,nm));}vts[nvt].cls=cls;vts[nvt++].vtbl=vt;}
 u32 o=gh_alloc(32,1);ST32(o,vt);ST32(o+4,1);ST32(o+8,user);ST32(o+12,user2);return o;}
u32 com_stub(void){return 0;}
