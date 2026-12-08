/**
 * @file    xh_os.cpp
 * @brief   X-HiBer-OS 的权威实现（C++）+ C 兼容层（浅封装转调）。
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * 调用链：
 *   用户 / 其余库  →  XH::OS::*（本文件上半部分）
 *   C 工程        →  XH_OS_*（本文件下半部分，仅转调上面的类）
 *                    →  XH_OS_BSP_*（后端库实现的原语）
 */
#include "xh_os.hpp"

#include "xh_os_bsp.h"

namespace XH {
namespace OS {

// ---------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------
uint32_t Time::Millis()
{
  return XH_OS_BSP_TickGet();
}

uint32_t Time::Cycles()
{
  return XH_OS_BSP_CycleCount();
}

uint32_t Time::CyclesPerUs()
{
  return XH_OS_BSP_CyclesPerUs();
}

void Time::Delay(uint32_t ms)
{
  XH_OS_BSP_Delay(ms);
}

void Time::Yield()
{
  XH_OS_BSP_Yield();
}

// ---------------------------------------------------------------------------
// Critical
// ---------------------------------------------------------------------------
uint32_t Critical::Enter()
{
  return XH_OS_BSP_CriticalEnter();
}

void Critical::Exit(uint32_t token)
{
  XH_OS_BSP_CriticalExit(token);
}

// ---------------------------------------------------------------------------
// Thread
// ---------------------------------------------------------------------------
XH_Status Thread::Create(const char *name, XH_OS_ThreadFn fn, void *arg,
                         uint32_t stack_size, XH_OS_Priority priority)
{
  XH_OS_ThreadCfg cfg;
  cfg.name = name;
  cfg.stack_size = stack_size;
  cfg.priority = priority;
  cfg.stack_in_ccm = false;
  return XH_OS_BSP_ThreadCreate(&cfg, fn, arg, &handle_);
}

XH_Status Thread::Terminate()
{
  return XH_OS_BSP_ThreadTerminate(handle_);
}

Thread Thread::Self()
{
  return Thread(XH_OS_BSP_ThreadSelf());
}

// ---------------------------------------------------------------------------
// Semaphore
// ---------------------------------------------------------------------------
XH_Status Semaphore::Create(uint32_t initial, uint32_t max)
{
  handle_ = XH_OS_BSP_SemCreate(initial, max);
  return (handle_ != nullptr) ? XH_STATUS_OK : XH_STATUS_NO_MEM;
}

XH_Status Semaphore::Wait(uint32_t timeout_ms)
{
  return XH_OS_BSP_SemWait(handle_, timeout_ms);
}

XH_Status Semaphore::Post()
{
  return XH_OS_BSP_SemPost(handle_);
}

XH_Status Semaphore::PostFromISR(bool *woken)
{
  return XH_OS_BSP_SemPostFromISR(handle_, woken);
}

uint32_t Semaphore::Count() const
{
  return XH_OS_BSP_SemGetCount(handle_);
}

void Semaphore::Delete()
{
  if (handle_ != nullptr) {
    XH_OS_BSP_SemDelete(handle_);
    handle_ = nullptr;
  }
}

// ---------------------------------------------------------------------------
// Mutex
// ---------------------------------------------------------------------------
XH_Status Mutex::Create()
{
  handle_ = XH_OS_BSP_MutexCreate();
  return (handle_ != nullptr) ? XH_STATUS_OK : XH_STATUS_NO_MEM;
}

XH_Status Mutex::Lock(uint32_t timeout_ms)
{
  return XH_OS_BSP_MutexLock(handle_, timeout_ms);
}

XH_Status Mutex::Unlock()
{
  return XH_OS_BSP_MutexUnlock(handle_);
}

void Mutex::Delete()
{
  if (handle_ != nullptr) {
    XH_OS_BSP_MutexDelete(handle_);
    handle_ = nullptr;
  }
}

// ---------------------------------------------------------------------------
// System
// ---------------------------------------------------------------------------
XH_Status System::Init(const XH_OS_Config *cfg)
{
  return XH_OS_BSP_Init(cfg);
}

XH_OS_Style System::Style()
{
  return XH_OS_BSP_GetStyle();
}

bool System::IsRunning()
{
  return XH_OS_BSP_IsRunning();
}

}  // namespace OS
}  // namespace XH

// ===========================================================================
// C 兼容层：只做转调，不含任何逻辑
// ===========================================================================
extern "C" {

XH_OS_Style XH_OS_v1_GetStyle(void)
{
  return XH::OS::System::Style();
}

XH_Status XH_OS_v1_Init(const XH_OS_Config *cfg)
{
  return XH::OS::System::Init(cfg);
}

bool XH_OS_v1_IsRunning(void)
{
  return XH::OS::System::IsRunning();
}

uint32_t XH_OS_v1_TickGet(void)
{
  return XH::OS::Time::Millis();
}

uint32_t XH_OS_v1_CycleCount(void)
{
  return XH::OS::Time::Cycles();
}

uint32_t XH_OS_v1_CyclesPerUs(void)
{
  return XH::OS::Time::CyclesPerUs();
}

void XH_OS_v1_Delay(uint32_t ms)
{
  XH::OS::Time::Delay(ms);
}

void XH_OS_v1_Yield(void)
{
  XH::OS::Time::Yield();
}

uint32_t XH_OS_v1_CriticalEnter(void)
{
  return XH::OS::Critical::Enter();
}

void XH_OS_v1_CriticalExit(uint32_t token)
{
  XH::OS::Critical::Exit(token);
}

XH_Status XH_OS_v1_ThreadCreate(const XH_OS_ThreadCfg *cfg, XH_OS_ThreadFn fn, void *arg,
                             XH_OS_Thread *out)
{
  const XH_OS_ThreadCfg def = {nullptr, 0u, XH_OS_PRIO_NORMAL, false};
  const XH_OS_ThreadCfg *use = (cfg != nullptr) ? cfg : &def;
  /* 直接走 BSP 原语：C 兼容层必须把 stack_in_ccm 等字段原样透传，
     不能经过 C++ 类的便捷重载（那会丢掉字段）。 */
  XH_OS_Thread handle = nullptr;
  const XH_Status st =
      XH_OS_BSP_ThreadCreate(use, fn, arg, &handle);
  if (out != nullptr) {
    *out = handle;
  }
  return st;
}

XH_Status XH_OS_v1_ThreadTerminate(XH_OS_Thread thread)
{
  return XH::OS::Thread(thread).Terminate();
}

XH_OS_Thread XH_OS_v1_ThreadSelf(void)
{
  return XH::OS::Thread::Self().Handle();
}

XH_OS_Sem XH_OS_v1_SemCreate(uint32_t initial, uint32_t max)
{
  XH::OS::Semaphore sem;
  return (sem.Create(initial, max) == XH_STATUS_OK) ? sem.Handle() : nullptr;
}

XH_Status XH_OS_v1_SemWait(XH_OS_Sem sem, uint32_t timeout_ms)
{
  return XH::OS::Semaphore(sem).Wait(timeout_ms);
}

XH_Status XH_OS_v1_SemPost(XH_OS_Sem sem)
{
  return XH::OS::Semaphore(sem).Post();
}

XH_Status XH_OS_v1_SemPostFromISR(XH_OS_Sem sem, bool *woken)
{
  return XH::OS::Semaphore(sem).PostFromISR(woken);
}

uint32_t XH_OS_v1_SemGetCount(XH_OS_Sem sem)
{
  return XH::OS::Semaphore(sem).Count();
}

void XH_OS_v1_SemDelete(XH_OS_Sem sem)
{
  XH::OS::Semaphore(sem).Delete();
}

XH_OS_Mutex XH_OS_v1_MutexCreate(void)
{
  XH::OS::Mutex mutex;
  return (mutex.Create() == XH_STATUS_OK) ? mutex.Handle() : nullptr;
}

XH_Status XH_OS_v1_MutexLock(XH_OS_Mutex mutex, uint32_t timeout_ms)
{
  return XH::OS::Mutex(mutex).Lock(timeout_ms);
}

XH_Status XH_OS_v1_MutexUnlock(XH_OS_Mutex mutex)
{
  return XH::OS::Mutex(mutex).Unlock();
}

void XH_OS_v1_MutexDelete(XH_OS_Mutex mutex)
{
  XH::OS::Mutex(mutex).Delete();
}

}  // extern "C"
