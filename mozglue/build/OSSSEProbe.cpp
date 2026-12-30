/* -*- Mode: C++; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 2 -*- */
/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

/*
 * Finds out whether threads keep their SSE and AVX registers. Windows 95 and
 * Windows NT before 5.0 don't save the SSE ones by themselves, and nothing
 * before Windows 7 saves the upper halves of the AVX ones, but a driver can add
 * it. No driver is looked for by name: this tries what we depend on.
 *
 *  1. Does an SSE instruction run, and is AVX switched on, on every CPU?
 *  2. Two threads take turns loading their own values, moving from CPU to CPU.
 *     Each must find its own values again. This fails if something only
 *     switched SSE on.
 *  3. A thread uses the registers and ends; then two new threads load theirs
 *     and spin without any call, so that only the timer switches them. A driver
 *     may miss that the first of them owns the registers, and lose them once.
 *
 * Steps 2 and 3 run once for SSE, if the system doesn't save it itself, and
 * once more for AVX, if something switched that on. Whatever is unclear counts
 * as no. Each takes about a quarter of a second; without a driver there is
 * nothing to test and it takes no time.
 *
 * It starts threads and waits for them, so it can't be used while a DLL is
 * being loaded.
 */

#include <windows.h>

#if defined(__GNUC__) && defined(__i386__)

#include <cpuid.h>

namespace {

struct Registers
{
  DWORD mValue[8][8]; // XMM uses the first half of each
  DWORD mMXCSR;
};

const DWORD kDefaultMXCSR = 0x1F80;
const int kMaxCPUs = 32;
const LONG kMinSwitches = 6;
const DWORD kMaxSpinMs = 2000;
const DWORD kTimeoutMs = 10000;

// Not on the stack: if a thread doesn't end in time, it goes on using these.
DWORD_PTR sCPU[kMaxCPUs];
int sCPUs;
bool sAVX;
volatile LONG sStop;
volatile LONG sLastSpinner;
volatile LONG sSwitches;

struct Job
{
  DWORD mSeed;
  HANDLE mMine;
  HANDLE mOther;
  volatile LONG mLost;
  volatile LONG mDone;
};
Job sJob[2];

/* With flags that let the compiler use SSE itself, it must know that we change
 * these (an XMM register includes its YMM). Without, it doesn't accept them. */
#ifdef __SSE__
#define AND_REGISTERS \
  , "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7"
#else
#define AND_REGISTERS
#endif

/* xorps %xmm0,%xmm0 is 0F 57 C0. */
EXCEPTION_DISPOSITION __cdecl
ProbeHandler(EXCEPTION_RECORD* aRecord, void* aFrame, CONTEXT* aContext, void*)
{
  const BYTE* insn = reinterpret_cast<const BYTE*>(aContext->Eip);
  if (!(aRecord->ExceptionFlags & 6 /* unwinding */) &&
      aRecord->ExceptionCode == DWORD(EXCEPTION_ILLEGAL_INSTRUCTION) &&
      insn[0] == 0x0F && insn[1] == 0x57 && insn[2] == 0xC0) {
    aContext->Eip += 3;
    aContext->Eax = 0;
    return ExceptionContinueExecution;
  }
  return ExceptionContinueSearch;
}

/* The handler goes on the thread's own chain. NT 3.51 doesn't let a filter of
 * SetUnhandledExceptionFilter continue here. */
__attribute__((noinline)) bool
SSEInstructionRuns()
{
  DWORD runs = 1;
  __asm__ __volatile__(
    "pushl %1\n\t"
    "pushl %%fs:0\n\t"
    "movl %%esp, %%fs:0\n\t"
    "xorps %%xmm0, %%xmm0\n\t"
    "popl %%fs:0\n\t"
    "addl $4, %%esp\n\t"
    : "+a"(runs)
    : "r"(ProbeHandler)
    : "memory", "cc" AND_REGISTERS);
  return runs != 0;
}

/* Whether something switched the AVX registers on, on this CPU. */
bool
AVXIsOn()
{
  unsigned a, b, c, d;
  if (!__get_cpuid(1, &a, &b, &c, &d) || !(c & (1u << 27)) || !(c & (1u << 28))) {
    return false;
  }
  __asm__ __volatile__(".byte 0x0f, 0x01, 0xd0" /* xgetbv */ : "=a"(a), "=d"(d) : "c"(0));
  return (a & 6) == 6;
}

void
Fill(Registers& aRegs, DWORD aSeed)
{
  for (DWORD i = 0; i < 8; i++) {
    for (DWORD j = 0; j < 8; j++) {
      aRegs.mValue[i][j] = aSeed * 0x01010101u + i * 16 + j;
    }
  }
  // Exceptions stay masked; the rounding mode depends on the seed.
  aRegs.mMXCSR = kDefaultMXCSR | ((aSeed & 3) << 13);
}

bool
Same(const Registers& aWant, const Registers& aGot)
{
  for (int i = 0; i < 8; i++) {
    for (int j = 0; j < (sAVX ? 8 : 4); j++) {
      if (aWant.mValue[i][j] != aGot.mValue[i][j]) {
        return false;
      }
    }
  }
  // Without the sticky exception flags.
  return !((aWant.mMXCSR ^ aGot.mMXCSR) & 0xFFC0);
}

#define EACH_REGISTER(M) \
  M("0", "0") M("1", "32") M("2", "64") M("3", "96") \
  M("4", "128") M("5", "160") M("6", "192") M("7", "224")
#define LOAD_XMM(R, O) "movups " O "(%1), %%xmm" R "\n\t"
#define LOAD_YMM(R, O) "vmovups " O "(%1), %%ymm" R "\n\t"
#define STORE_XMM(R, O) "movups %%xmm" R ", " O "(%2)\n\t"
#define STORE_YMM(R, O) "vmovups %%ymm" R ", " O "(%2)\n\t"
#define SPIN "1: decl %0\n\t" "jnz 1b\n\t"

void
Load(const Registers& aIn)
{
  if (sAVX) {
    __asm__ __volatile__(EACH_REGISTER(LOAD_YMM) "ldmxcsr 256(%1)"
                         :: "r"(0), "r"(&aIn)
                         : "memory" AND_REGISTERS);
  } else {
    __asm__ __volatile__(EACH_REGISTER(LOAD_XMM) "ldmxcsr 256(%1)"
                         :: "r"(0), "r"(&aIn)
                         : "memory" AND_REGISTERS);
  }
}

void
Store(Registers& aOut)
{
  if (sAVX) {
    __asm__ __volatile__(EACH_REGISTER(STORE_YMM) "stmxcsr 256(%2)"
                         :: "r"(0), "r"(0), "r"(&aOut) : "memory");
  } else {
    __asm__ __volatile__(EACH_REGISTER(STORE_XMM) "stmxcsr 256(%2)"
                         :: "r"(0), "r"(0), "r"(&aOut) : "memory");
  }
}

/* A switch between loading and storing must not show. */
void
LoadSpinStore(const Registers& aIn, Registers& aOut)
{
  DWORD count = 50000;
  if (sAVX) {
    __asm__ __volatile__(EACH_REGISTER(LOAD_YMM) "ldmxcsr 256(%1)\n\t" SPIN
                         EACH_REGISTER(STORE_YMM) "stmxcsr 256(%2)"
                         : "+r"(count) : "r"(&aIn), "r"(&aOut)
                         : "memory", "cc" AND_REGISTERS);
  } else {
    __asm__ __volatile__(EACH_REGISTER(LOAD_XMM) "ldmxcsr 256(%1)\n\t" SPIN
                         EACH_REGISTER(STORE_XMM) "stmxcsr 256(%2)"
                         : "+r"(count) : "r"(&aIn), "r"(&aOut)
                         : "memory", "cc" AND_REGISTERS);
  }
}

/* Leave nothing odd behind: without a driver that saves it, the next program
 * to use SSE would get our MXCSR. */
void
Reset()
{
  DWORD mxcsr = kDefaultMXCSR;
  __asm__ __volatile__("ldmxcsr %0" :: "m"(mxcsr));
  if (sAVX) {
    __asm__ __volatile__(".byte 0xc5, 0xf8, 0x77" /* vzeroupper */
                         ::: "memory" AND_REGISTERS);
  }
}

DWORD WINAPI
UseAndEnd(void*)
{
  Registers regs;
  Fill(regs, 0x77);
  regs.mMXCSR = kDefaultMXCSR;
  Load(regs);
  return 0;
}

/* Both threads run turn i on CPU i, then move on with their values loaded. */
DWORD WINAPI
TakeTurns(void* aArg)
{
  Job* job = static_cast<Job*>(aArg);
  HANDLE self = GetCurrentThread();
  Registers want, got;
  Fill(want, job->mSeed);
  if (!SetThreadAffinityMask(self, sCPU[0])) {
    return 0;
  }
  for (int i = 0; i < 8 + 2 * sCPUs; i++) {
    if (WaitForSingleObject(job->mMine, kTimeoutMs) != WAIT_OBJECT_0) {
      return 0;
    }
    if (i) {
      Store(got);
      if (!Same(want, got)) {
        InterlockedIncrement(const_cast<LONG*>(&job->mLost));
      }
    }
    Load(want);
    if (sCPUs > 1 && !SetThreadAffinityMask(self, sCPU[(i + 1) % sCPUs])) {
      return 0;
    }
    SetEvent(job->mOther);
  }
  Reset();
  job->mDone = 1;
  return 0;
}

DWORD WINAPI
SpinUntilStopped(void* aArg)
{
  Job* job = static_cast<Job*>(aArg);
  Registers want, got;
  if (!SetThreadAffinityMask(GetCurrentThread(), sCPU[0])) {
    return 0;
  }
  Fill(want, job->mSeed);
  while (!sStop) {
    LONG id = job->mSeed;
    if (InterlockedExchange(const_cast<LONG*>(&sLastSpinner), id) != id) {
      InterlockedIncrement(const_cast<LONG*>(&sSwitches));
    }
    LoadSpinStore(want, got);
    if (!Same(want, got)) {
      InterlockedIncrement(const_cast<LONG*>(&job->mLost));
    }
  }
  Reset();
  job->mDone = 1;
  return 0;
}

/* Runs the function in two threads. True if both finished and lost nothing. */
bool
RunPair(LPTHREAD_START_ROUTINE aFunction, HANDLE aEvents[2], bool aSpin)
{
  HANDLE threads[2];
  DWORD id;
  sStop = 0;
  sSwitches = 0;
  sLastSpinner = 0;
  for (int i = 0; i < 2; i++) {
    sJob[i].mSeed = i ? 0x5A : 0x21;
    sJob[i].mMine = aEvents[i];
    sJob[i].mOther = aEvents[!i];
    sJob[i].mLost = 0;
    sJob[i].mDone = 0;
  }
  threads[0] = CreateThread(nullptr, 0, aFunction, &sJob[0], 0, &id);
  if (!threads[0]) {
    return false;
  }
  threads[1] = CreateThread(nullptr, 0, aFunction, &sJob[1], 0, &id);
  if (threads[1] && aSpin) {
    DWORD start = GetTickCount();
    while (sSwitches < kMinSwitches && GetTickCount() - start < kMaxSpinMs) {
      Sleep(20);
    }
  }
  bool switched = !aSpin || sSwitches >= kMinSwitches;
  sStop = 1;
  SetEvent(aEvents[0]);
  bool ended = true;
  for (int i = 0; i < 2; i++) {
    if (threads[i]) {
      // Longer than a thread waits for its turn.
      ended = WaitForSingleObject(threads[i], 2 * kTimeoutMs) == WAIT_OBJECT_0 && ended;
      CloseHandle(threads[i]);
    }
  }
  return threads[1] && ended && switched && sJob[0].mDone && sJob[1].mDone &&
         !sJob[0].mLost && !sJob[1].mLost;
}

/* Fills in sCPU. aAVX tells whether AVX is on as well. */
bool
SSERunsOnEveryCPU(bool& aAVX)
{
  DWORD_PTR process, system;
  aAVX = true;
  if (!GetProcessAffinityMask(GetCurrentProcess(), &process, &system) || !process) {
    return false;
  }
  HANDLE self = GetCurrentThread();
  bool runs = true;
  sCPUs = 0;
  for (int i = 0; i < kMaxCPUs && runs; i++) {
    DWORD_PTR cpu = DWORD_PTR(1) << i;
    if (process & cpu) {
      sCPU[sCPUs++] = cpu;
      runs = SetThreadAffinityMask(self, cpu) && SSEInstructionRuns();
      aAVX = runs && aAVX && AVXIsOn();
    }
  }
  SetThreadAffinityMask(self, process);
  return runs;
}

/* Steps 2 and 3, for the registers that sAVX selects. */
bool
ThreadsKeepRegisters()
{
  HANDLE events[2];
  events[0] = CreateEventA(nullptr, FALSE, FALSE, nullptr);
  events[1] = CreateEventA(nullptr, FALSE, FALSE, nullptr);
  bool saved = events[0] && events[1] && RunPair(TakeTurns, events, false);
  if (saved) {
    DWORD id;
    HANDLE thread = CreateThread(nullptr, 0, UseAndEnd, nullptr, 0, &id);
    saved = thread && WaitForSingleObject(thread, kTimeoutMs) == WAIT_OBJECT_0;
    if (thread) {
      CloseHandle(thread);
    }
    Sleep(20);
    saved = saved && RunPair(SpinUntilStopped, events, true);
  }
  // The events stay open on failure: a thread may still be waiting for one.
  if (saved) {
    CloseHandle(events[0]);
    CloseHandle(events[1]);
  }
  return saved;
}

} // namespace

/* aOSSavesSSE: the system saves the SSE registers itself; only test AVX.
 * Returns 1 if SSE can be used, plus 2 if AVX can. */
extern "C" int
MozProbeOSSavesSSE(int aOSSavesSSE)
{
  unsigned a, b, c, d;
  bool avx;
  // FXSR and SSE
  if (!__get_cpuid(1, &a, &b, &c, &d) || (d & (3u << 24)) != (3u << 24) ||
      !SSERunsOnEveryCPU(avx)) {
    return 0;
  }
  sAVX = false;
  if (!aOSSavesSSE && !ThreadsKeepRegisters()) {
    return 0;
  }
  if (!avx) {
    return 1;
  }
  sAVX = true;
  return ThreadsKeepRegisters() ? 3 : 1;
}

#else

extern "C" int
MozProbeOSSavesSSE(int)
{
  return 0;
}

#endif
