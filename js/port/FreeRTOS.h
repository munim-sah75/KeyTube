/* KeyTube: the tiny part of FreeRTOS that QuickJS asks for (no threads, one clock, one allocator) */
#include <stddef.h>
#include <stdint.h>
typedef unsigned UBaseType_t; typedef unsigned TickType_t;
typedef struct { unsigned xOverflowCount, xTimeOnEntering; } TimeOut_t;
#define portMAX_DELAY 0xffffffffu
#define configTICK_RATE_HZ 1000
static inline void vTaskSetTimeOutState(TimeOut_t* t) { t->xOverflowCount = 0; t->xTimeOnEntering = 0; }
void* pvPortMalloc(size_t n);
void vPortFree(void* p);
