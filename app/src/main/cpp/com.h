#pragma once
#include "shim.h"
typedef struct{const char*name;int nargs;u32(*fn)(void);}ComM;
u32 host_register(u32(*fn)(void),int nargs,const char*name);
// create COM object: vtable of methods (NULL fn => logged stub returning 0). obj layout: [0]=vtbl [4]=refs [8]=user [12]=user2
u32 com_new(const char*cls,const ComM*m,int n,u32 user,u32 user2);
#define THIS ARG(0)
#define OBJ_USER(o) LD32((o)+8)
#define OBJ_USER2(o) LD32((o)+12)
