#pragma once
#define YT_LOG_H
#include <stdio.h>
#include <stdarg.h>
static inline void LogF(const char* f,...){ va_list a; va_start(a,f); printf("   log: "); vprintf(f,a); puts(""); va_end(a); }
