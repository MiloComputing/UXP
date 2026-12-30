/* -*- Mode: C++; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 2 -*- */
/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

/*
 * MozOSSavesSSE() tells whether the operating system looks after the SSE
 * registers. Every run-time check for SSE has to ask this as well as cpuid.
 *
 * The kernels of Windows NT before 5.0 (Windows 2000) have no code to save the
 * SSE registers when they switch threads. Without help, SSE instructions fault
 * there (CR4.OSFXSR is clear), or threads overwrite each other's registers if
 * something has set that bit. So trying an instruction is not a valid test.
 *
 * Windows 95 doesn't save them either; Windows 98 was the first that did.
 *
 * A driver can add the saving, such as intlfxsr.sys, which comes with NT 4.0
 * SP6a and works with Intel CPUs. So on these systems the browser tests at
 * start-up whether threads keep their registers (mozilla::DetectOSSavesSSE()
 * in mozglue), before it loads xul.dll and the other libraries. The answer is
 * passed on in an environment variable, because this function is used in many
 * DLLs. In a program that doesn't run the test, the answer is no.
 *
 * MozOSSavesAVX() is the same question for the upper halves of the AVX
 * registers, which Windows saves since Windows 7. An older system leaves AVX off,
 * so checking xgetbv is normally enough, but a driver can switch it on there
 * too, with or without saving. Ask this in addition to xgetbv. The browser's test
 * covers it on every system before Windows 7.
 *
 * MMX is not affected: its registers are the x87 ones, which NT does save.
 *
 * This header is used from C and C++, and by third-party libraries, so it must
 * not include <windows.h>.
 */

#ifndef mozilla_OSSavesSSE_h
#define mozilla_OSSavesSSE_h

#if defined(_WIN32) && (defined(__i386__) || defined(_M_IX86))

#ifdef __cplusplus
extern "C"
#else
extern
#endif
__declspec(dllimport) unsigned long __stdcall GetVersion(void);

#ifdef __cplusplus
extern "C"
#else
extern
#endif
__declspec(dllimport) unsigned long __stdcall
GetEnvironmentVariableA(const char*, char*, unsigned long);

#define MOZ_OS_SAVES_SSE_VARIABLE "MOZ_OS_SAVES_SSE"
#define MOZ_OS_SAVES_AVX_VARIABLE "MOZ_OS_SAVES_AVX"

/* Whether this system saves the SSE registers without the help of a driver. */
static __inline int
MozOSAlwaysSavesSSE(void)
{
  unsigned long version = GetVersion();
  /* The top bit is set on Windows 95 (4.0), 98 (4.10) and Me (4.90). */
  if (version & 0x80000000UL) {
    return ((version >> 8) & 0xFF) >= 10;
  }
  return (version & 0xFF) >= 5;
}

/* The same for AVX: Windows 7 (6.1) and later. */
static __inline int
MozOSAlwaysSavesAVX(void)
{
  unsigned long version = GetVersion();
  unsigned long major = version & 0xFF;
  return !(version & 0x80000000UL) &&
         (major > 6 || (major == 6 && ((version >> 8) & 0xFF) >= 1));
}

static __inline int
MozOSTestPassed(const char* variable)
{
  char value[2];
  return GetEnvironmentVariableA(variable, value, sizeof(value)) == 1 && value[0] == '1';
}

static __inline int
MozOSSavesSSE(void)
{
  return MozOSAlwaysSavesSSE() || MozOSTestPassed(MOZ_OS_SAVES_SSE_VARIABLE);
}

static __inline int
MozOSSavesAVX(void)
{
  return MozOSAlwaysSavesAVX() || MozOSTestPassed(MOZ_OS_SAVES_AVX_VARIABLE);
}

#else

static __inline int
MozOSSavesSSE(void)
{
  return 1;
}

static __inline int
MozOSSavesAVX(void)
{
  return 1;
}

static __inline int
MozOSAlwaysSavesAVX(void)
{
  return 1;
}

#endif

#endif /* mozilla_OSSavesSSE_h */
