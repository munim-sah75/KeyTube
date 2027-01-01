#pragma once
#define YT_LOG_H
#include "e32base.h"
inline void LogF(const char* f,...){ std::string g(f); va_list a; va_start(a,f); printf("   log: "); for(size_t i=0;i<g.size();i++){ if(g[i]!='%'){putchar(g[i]);continue;} i++; if(g[i]=='d') printf("%d",va_arg(a,int)); else if(g[i]=='s') printf("%s",va_arg(a,const char*)); else if(g[i]=='S') printf("%s",va_arg(a,TDesC8*)->s().c_str()); } puts(""); va_end(a); }
