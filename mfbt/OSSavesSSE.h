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
 * NT 4.0 SP6a comes with a driver, intlfxsr.sys, that adds the saving on Intel
 * CPUs. This function doesn't look for it yet: it says no for every NT below 5.0.
 *
 * Windows 95 doesn't save them either; Windows 98 was the first that did.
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

static __inline int
MozOSSavesSSE(void)
{
  unsigned long version = GetVersion();
  /* The top bit is set on Windows 95 (4.0), 98 (4.10) and Me (4.90). */
  if (version & 0x80000000UL) {
    return ((version >> 8) & 0xFF) >= 10;
  }
  return (version & 0xFF) >= 5;
}

#else

static __inline int
MozOSSavesSSE(void)
{
  return 1;
}

#endif

#endif /* mozilla_OSSavesSSE_h */
