/*
 * What the CPU says about SSE, what MozOSSavesSSE() says, whether an SSE
 * instruction runs, and whether threads keep their own SSE registers (20 s).
 * First comes the browser's own test: 0 no, 1 SSE, 3 SSE and AVX. This program
 * doesn't pass its result on, so MozOSSavesSSE() stays 0 on 95 and NT < 5.0.
 * Build: g++ -O1 -march=pentium2 -msse -I<source>/mfbt ssetest.c \
 *        <source>/mozglue/build/OSSSEProbe.cpp -o ssetest.exe
 */
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <cpuid.h>
#include "OSSavesSSE.h"
extern "C" int MozProbeOSSavesSSE(int);
static volatile LONG bad,loops;static DWORD tend;
static LONG WINAPI h(EXCEPTION_POINTERS*e){printf("SSE instruction: exception %08lx\n",e->ExceptionRecord->ExceptionCode);fflush(stdout);ExitProcess(1);return 0;}
static DWORD WINAPI t(LPVOID p){
  unsigned v[4],o[8][4];int i,n=(int)(INT_PTR)p,k=0;for(i=0;i<4;i++)v[i]=0x01010101u*(n+1)+i;
  while(GetTickCount()<tend){int d=(k++&15)?200000:0;
    __asm__ volatile("movups (%0),%%xmm0;movaps %%xmm0,%%xmm1;movaps %%xmm0,%%xmm2;movaps %%xmm0,%%xmm3;movaps %%xmm0,%%xmm4;movaps %%xmm0,%%xmm5;movaps %%xmm0,%%xmm6;movaps %%xmm0,%%xmm7"::"r"(v):"memory");
    if(d)__asm__ volatile("1: decl %0; jnz 1b":"+r"(d));else Sleep(1);
    __asm__ volatile("movups %%xmm0,(%0);movups %%xmm1,16(%0);movups %%xmm2,32(%0);movups %%xmm3,48(%0);movups %%xmm4,64(%0);movups %%xmm5,80(%0);movups %%xmm6,96(%0);movups %%xmm7,112(%0)"::"r"(o):"memory");
    for(i=0;i<8;i++)if(memcmp(o[i],v,16)){InterlockedIncrement((LONG*)&bad);break;}
    InterlockedIncrement((LONG*)&loops);}
  return 0;}
int main(void){HANDLE a[6];DWORD id;int i;SetUnhandledExceptionFilter(h);
{unsigned a,b,c,d;DWORD v=GetVersion();__cpuid(1,a,b,c,d);
printf("Windows %lu.%lu%s  cpuid: MMX %d SSE %d SSE2 %d  MozOSSavesSSE %d\n",v&0xff,(v>>8)&0xff,(v&0x80000000)?" (9x)":"",(d>>23)&1,(d>>25)&1,(d>>26)&1,MozOSSavesSSE());}
{DWORD t0=GetTickCount();int r=MozProbeOSSavesSSE(MozOSAlwaysSavesSSE());printf("Browser's test: %d (%lu ms)\n",r,GetTickCount()-t0);fflush(stdout);}
printf("IsProcessorFeaturePresent: SSE %d SSE2 %d\n",!!IsProcessorFeaturePresent(6),!!IsProcessorFeaturePresent(10));fflush(stdout);
__asm__ volatile("xorps %%xmm0,%%xmm0":::"memory");printf("SSE instruction: ran\n");fflush(stdout);
tend=GetTickCount()+20000;for(i=0;i<6;i++)a[i]=CreateThread(0,0,t,(LPVOID)(INT_PTR)i,0,&id);WaitForMultipleObjects(6,a,TRUE,INFINITE);
printf("6 threads, %ld rounds, %ld with changed SSE registers\n",loops,bad);return 0;}
