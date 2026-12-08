/**
 * @file    xh_os_bsp.h
 * @brief   X-HiBer-OS 的 BSP 内部接口（后端库实现，非公开接口）。
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * 分层：
 *   xh_os.hpp  C++ 类   ← 权威接口，用户直接使用
 *   xh_os.h    C 函数   ← 浅封装兼容层，转调 C++ 类
 *   本文件     后端原语 ← 由 cmsis_v2 / cmsis_v1 / none 之一实现
 *
 * 除本库自身外，任何代码都不应包含本头文件。
 */
#ifndef XH_OS_BSP_H
#define XH_OS_BSP_H

#include "xh_os.h"

#ifdef __cplusplus
extern "C" {
#endif

XH_OS_Style XH_OS_BSP_GetStyle(void);
XH_Status XH_OS_BSP_Init(const XH_OS_Config *cfg);
bool XH_OS_BSP_IsRunning(void);

uint32_t XH_OS_BSP_TickGet(void);
void XH_OS_BSP_Delay(uint32_t ms);
void XH_OS_BSP_Yield(void);

/**
 * 周期计数原语（契约见 docs/porting.md 第 3.2 节）：
 *   - 有硬件周期计数器（Cortex-M3/M4/M7 的 DWT CYCCNT）时返回 CPU 周期，
 *     内部幂等使能 DEMCR.TRCENA / DWT.CYCCNTENA，无需调用方初始化；
 *   - 否则退化为微秒计数（CyclesPerUs 返回 1）；
 *   - 完全无时间基准时 CyclesPerUs 返回 0（调用方必须判 0）。
 *   两者均 ISR 安全：只读寄存器 / 只读 tick，无锁。
 */
uint32_t XH_OS_BSP_CycleCount(void);
uint32_t XH_OS_BSP_CyclesPerUs(void);

uint32_t XH_OS_BSP_CriticalEnter(void);
void XH_OS_BSP_CriticalExit(uint32_t token);

XH_Status XH_OS_BSP_ThreadCreate(const XH_OS_ThreadCfg *cfg,
                                 XH_OS_ThreadFn fn,
                                 void *arg,
                                 XH_OS_Thread *out);
XH_Status XH_OS_BSP_ThreadTerminate(XH_OS_Thread thread);
XH_OS_Thread XH_OS_BSP_ThreadSelf(void);

XH_OS_Sem XH_OS_BSP_SemCreate(uint32_t initial, uint32_t max);
XH_Status XH_OS_BSP_SemWait(XH_OS_Sem sem, uint32_t timeout_ms);
XH_Status XH_OS_BSP_SemPost(XH_OS_Sem sem);
XH_Status XH_OS_BSP_SemPostFromISR(XH_OS_Sem sem, bool *woken);
uint32_t XH_OS_BSP_SemGetCount(XH_OS_Sem sem);
void XH_OS_BSP_SemDelete(XH_OS_Sem sem);

XH_OS_Mutex XH_OS_BSP_MutexCreate(void);
XH_Status XH_OS_BSP_MutexLock(XH_OS_Mutex mutex, uint32_t timeout_ms);
XH_Status XH_OS_BSP_MutexUnlock(XH_OS_Mutex mutex);
void XH_OS_BSP_MutexDelete(XH_OS_Mutex mutex);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XH_OS_BSP_H */
