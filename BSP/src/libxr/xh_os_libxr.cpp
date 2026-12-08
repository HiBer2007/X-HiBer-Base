/**
 * @file    xh_os_libxr.cpp
 * @brief   X-HiBer OS 子系统 —— LibXR 后端（LibXR / XRobot 框架）。
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * 设计：
 *   - 线程 / 信号量 / 互斥量全部落到 `LibXR::Thread` / `LibXR::Semaphore` / `LibXR::Mutex`；
 *   - 时间基准优先用应用提供的 `cfg->tick_fn`（典型是 HAL_GetTick），否则退到
 *     `LibXR::Thread::GetTime()`（LibXR Timebase）；
 *   - 临界区沿用接口层的 `XH_IrqSave` / `XH_IrqRestore`（PRIMASK），线程与 ISR 语义一致；
 *   - LibXR 没有暴露的能力（终止线程、调度器状态、当前线程句柄）直接用其底层
 *     FreeRTOS 原语补齐 —— LibXR 的 freertos 适配层本身就依赖 FreeRTOS，
 *     因此这不算引入新依赖，但需要工程里 `configUSE_TRACE_FACILITY` 等配置正常。
 *
 * 编译前提：
 *   - LibXR 头文件可见（`XH_LIBXR_DIR`，并包含 `system/freertos` 与 `src/*` 若干目录）；
 *   - LibXR 与 HAL 用同一套 FreeRTOS，`configTICK_RATE_HZ == 1000`（LibXR 要求）。
 *
 * 与 CMSIS 后端的差异（明确记录，避免误判）：
 *   - `stack_in_ccm` 在本后端**不生效**：LibXR 的 Thread::Create 固定走 xTaskCreate 动态创建；
 *   - `XH_OS_BSP_SemCreate` 的上限恒为 `UINT32_MAX`（LibXR 的计数信号量语义）。
 */
#include "xh_os.h"
#include "xh_os_bsp.h"

/* 只取需要的子系统头：libxr.hpp 会把 Eigen/中间件一起拖进来，对 OS 后端是浪费。 */
#include "libxr_system.hpp"
#include "mutex.hpp"
#include "semaphore.hpp"
#include "thread.hpp"

/* 周期计数优先走 DWT（与 cmsis 后端一致），但仅在编译环境确实提供
   CMSIS 设备头时启用：LibXR 的 freertos 适配层经 FreeRTOS.h 引入
   FreeRTOSConfig.h，CubeMX 工程惯例在其中定义 CMSIS_device_header 宏。
   取不到该宏时按契约退化为 tick_fn 的微秒计数 —— 刻意不使用
   LibXR::Thread::GetTime()（LibXR Timebase），避免把框架内部时基约束
   （configTICK_RATE_HZ == 1000 等）扩散到周期计数路径。 */
#ifdef CMSIS_device_header
#include CMSIS_device_header
#endif

#if defined(CMSIS_device_header) &&                                       \
    (defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__) ||             \
     defined(__ARM_ARCH_8M_MAIN__))
#define XH_OS_LIBXR_DWT 1
#else
#define XH_OS_LIBXR_DWT 0
#endif

namespace
{

/* LibXR 线程优先级只有 5 档，按 XH 的 1..48 区间线性映射。 */
LibXR::Thread::Priority XhToLibXrPriority(XH_OS_Priority prio)
{
  if (prio >= XH_OS_PRIO_REALTIME) {
    return LibXR::Thread::Priority::REALTIME;
  }
  if (prio >= XH_OS_PRIO_ABOVE_NORMAL) {
    return LibXR::Thread::Priority::HIGH;
  }
  if (prio >= XH_OS_PRIO_NORMAL) {
    return LibXR::Thread::Priority::MEDIUM;
  }
  if (prio > XH_OS_PRIO_IDLE) {
    return LibXR::Thread::Priority::LOW;
  }
  return LibXR::Thread::Priority::IDLE;
}

XH_Status XhFromLibXr(LibXR::ErrorCode ec)
{
  switch (ec) {
    case LibXR::ErrorCode::OK:          return XH_STATUS_OK;
    case LibXR::ErrorCode::TIMEOUT:     return XH_STATUS_TIMEOUT;
    case LibXR::ErrorCode::ARG_ERR:     return XH_STATUS_ARG_ERR;
    case LibXR::ErrorCode::STATE_ERR:   return XH_STATUS_STATE_ERR;
    case LibXR::ErrorCode::NO_MEM:      return XH_STATUS_NO_MEM;
    case LibXR::ErrorCode::NOT_SUPPORT: return XH_STATUS_NOT_SUPPORT;
    default:                            return XH_STATUS_FAILED;
  }
}

/* 应用提供的毫秒 tick；为空时退回 LibXR Timebase。 */
uint32_t (*g_tick_fn)(void) = nullptr;
bool g_inited = false;

#if XH_OS_LIBXR_DWT
/* DWT 使能幂等标志：DEMCR.TRCENA / DWT.CYCCNTENA 只置位一次。 */
volatile bool g_dwt_enabled = false;

void XhDwtEnableOnce()
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0u;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

uint32_t XhDwtRead() { return DWT->CYCCNT; }
#endif

}  // namespace

/* ------------------------------------------------------------------------- */
/* 句柄实体（对外仍是不透明指针）                                            */
/* ------------------------------------------------------------------------- */
extern "C" {

struct XH_OS_ThreadObj {
  LibXR::Thread *impl;
};

struct XH_OS_SemObj {
  LibXR::Semaphore *impl;
};

struct XH_OS_MutexObj {
  LibXR::Mutex *impl;
};

/* ------------------------------------------------------------------------- */
/* 风格 / 初始化                                                             */
/* ------------------------------------------------------------------------- */
XH_OS_Style XH_OS_BSP_GetStyle(void)
{
  return XH_OS_STYLE_LIBXR;
}

XH_Status XH_OS_BSP_Init(const XH_OS_Config *cfg)
{
  if (cfg != nullptr) {
    g_tick_fn = cfg->tick_fn;
  }
#if defined(XH_OS_LIBXR_CALL_PLATFORM_INIT) && (XH_OS_LIBXR_CALL_PLATFORM_INIT != 0)
  if (!g_inited) {
    /* 建 LibXR 的定时器任务；应用若自行调过就不要重复调。 */
    LibXR::PlatformInit();
    g_inited = true;
  }
#else
  g_inited = true;
#endif
  return XH_STATUS_OK;
}

bool XH_OS_BSP_IsRunning(void)
{
  return xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED;
}

/* ------------------------------------------------------------------------- */
/* 时间                                                                      */
/* ------------------------------------------------------------------------- */
uint32_t XH_OS_BSP_TickGet(void)
{
  if (g_tick_fn != nullptr) {
    return g_tick_fn();
  }
  return LibXR::Thread::GetTime();
}

void XH_OS_BSP_Delay(uint32_t ms)
{
  if (ms == 0u) {
    return;
  }
  if (XH_OS_BSP_IsRunning()) {
    LibXR::Thread::Sleep(ms);
  }
  /* 调度器未启动时无法阻塞延时：调用方应改用轮询或 HAL_Delay。 */
}

void XH_OS_BSP_Yield(void)
{
  if (XH_OS_BSP_IsRunning()) {
    LibXR::Thread::Yield();
  }
}

/* ------------------------------------------------------------------------- */
/* 周期计数：DWT 优先（有 CMSIS 设备头），否则 tick_fn 微秒退化                */
/* ------------------------------------------------------------------------- */
uint32_t XH_OS_BSP_CycleCount(void)
{
#if XH_OS_LIBXR_DWT
  if (!g_dwt_enabled) {
    /* 首次调用才使能；XH_IrqSave 在线程与 ISR 内语义一致，
       双重检查保证并发首个调用也只执行一次使能动作。 */
    const uint32_t token = XH_IrqSave();
    if (!g_dwt_enabled) {
      XhDwtEnableOnce();
      g_dwt_enabled = true;
    }
    XH_IrqRestore(token);
  }
  return XhDwtRead();
#else
  /* 退化模式：只用应用提供的 tick_fn（毫秒），不依赖 LibXR Timebase；
     无 tick 源时恒返回 0（与 CyclesPerUs 返回 0 对应）。 */
  return (g_tick_fn != nullptr) ? (g_tick_fn() * 1000u) : 0u;
#endif
}

uint32_t XH_OS_BSP_CyclesPerUs(void)
{
#if XH_OS_LIBXR_DWT
  /* 首次读到有效 SystemCoreClock 时计算并固定（只修正一次）；
     SystemCoreClock 为 0（时钟尚未初始化）期间安全返回 1。 */
  static uint32_t s_cycles_per_us = 0u;
  if (s_cycles_per_us == 0u) {
    const uint32_t mhz = SystemCoreClock / 1000000u;
    if (mhz != 0u) {
      s_cycles_per_us = mhz;
    }
  }
  return (s_cycles_per_us != 0u) ? s_cycles_per_us : 1u;
#else
  /* 退化模式计数单位已是微秒；完全无时间基准返回 0，调用方必须判 0。 */
  return (g_tick_fn != nullptr) ? 1u : 0u;
#endif
}

uint32_t XH_OS_BSP_CriticalEnter(void)
{
  return XH_IrqSave();
}

void XH_OS_BSP_CriticalExit(uint32_t token)
{
  XH_IrqRestore(token);
}

/* ------------------------------------------------------------------------- */
/* 线程                                                                      */
/* ------------------------------------------------------------------------- */
XH_Status XH_OS_BSP_ThreadCreate(const XH_OS_ThreadCfg *cfg,
                                 XH_OS_ThreadFn fn,
                                 void *arg,
                                 XH_OS_Thread *out)
{
  if (fn == nullptr) {
    return XH_STATUS_ARG_ERR;
  }

  auto *obj = new (std::nothrow) XH_OS_ThreadObj;
  if (obj == nullptr) {
    return XH_STATUS_NO_MEM;
  }
  obj->impl = new (std::nothrow) LibXR::Thread;
  if (obj->impl == nullptr) {
    delete obj;
    return XH_STATUS_NO_MEM;
  }

  const char *name = (cfg != nullptr && cfg->name != nullptr) ? cfg->name : "xh_os";
  const uint32_t stack = (cfg != nullptr && cfg->stack_size != 0u) ? cfg->stack_size : 1024u;
  const XH_OS_Priority prio =
      (cfg != nullptr) ? cfg->priority : XH_OS_PRIO_NORMAL;

  /* LibXR 的 Create 是模板：ArgType 推导为 void*，正好对应 XH_OS_ThreadFn。 */
  obj->impl->Create<void *>(arg, fn, name, stack, XhToLibXrPriority(prio));

  if (out != nullptr) {
    *out = obj;
  }
  return XH_STATUS_OK;
}

XH_Status XH_OS_BSP_ThreadTerminate(XH_OS_Thread thread)
{
  if (thread == nullptr || thread->impl == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  if (!XH_OS_BSP_IsRunning()) {
    return XH_STATUS_STATE_ERR;
  }
  vTaskDelete(static_cast<TaskHandle_t>(*thread->impl));
  delete thread->impl;   /* 不要手写 ~Thread() 后再 delete：析构会跑两次 */
  delete thread;
  return XH_STATUS_OK;
}

XH_OS_Thread XH_OS_BSP_ThreadSelf(void)
{
  /* LibXR 的 Current() 按值返回，拿不到可长期持有的句柄；直接用底层句柄。 */
  static XH_OS_ThreadObj s_self;
  static LibXR::Thread s_self_impl;
  s_self_impl = LibXR::Thread(xTaskGetCurrentTaskHandle());
  s_self.impl = &s_self_impl;
  return &s_self;
}

/* ------------------------------------------------------------------------- */
/* 信号量                                                                    */
/* ------------------------------------------------------------------------- */
XH_OS_Sem XH_OS_BSP_SemCreate(uint32_t initial, uint32_t max)
{
  if ((max != 0u) && (initial > max)) {
    return nullptr;
  }
  auto *obj = new (std::nothrow) XH_OS_SemObj;
  if (obj == nullptr) {
    return nullptr;
  }
  obj->impl = new (std::nothrow) LibXR::Semaphore(initial);
  if (obj->impl == nullptr) {
    delete obj;
    return nullptr;
  }
  return obj;
}

XH_Status XH_OS_BSP_SemWait(XH_OS_Sem sem, uint32_t timeout_ms)
{
  if (sem == nullptr || sem->impl == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  if (!XH_OS_BSP_IsRunning()) {
    /* 调度器未启动：退化为非阻塞查计数 */
    return (sem->impl->Value() > 0u) ? XhFromLibXr(sem->impl->Wait(0u))
                                     : XH_STATUS_TIMEOUT;
  }
  return XhFromLibXr(sem->impl->Wait(timeout_ms));
}

XH_Status XH_OS_BSP_SemPost(XH_OS_Sem sem)
{
  if (sem == nullptr || sem->impl == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  sem->impl->Post();
  return XH_STATUS_OK;
}

XH_Status XH_OS_BSP_SemPostFromISR(XH_OS_Sem sem, bool *woken)
{
  if (sem == nullptr || sem->impl == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  /* LibXR 的 PostFromCallback(true) 内部已做 portYIELD_FROM_ISR，
     调用方不需要再处理 *woken。 */
  sem->impl->PostFromCallback(true);
  if (woken != nullptr) {
    *woken = false;
  }
  return XH_STATUS_OK;
}

uint32_t XH_OS_BSP_SemGetCount(XH_OS_Sem sem)
{
  return (sem == nullptr || sem->impl == nullptr) ? 0u
                                                  : static_cast<uint32_t>(sem->impl->Value());
}

void XH_OS_BSP_SemDelete(XH_OS_Sem sem)
{
  if (sem == nullptr) {
    return;
  }
  if (sem->impl != nullptr) {
    delete sem->impl;   /* 同上：显式析构 + delete 会双重释放 */
  }
  delete sem;
}

/* ------------------------------------------------------------------------- */
/* 互斥量                                                                    */
/* ------------------------------------------------------------------------- */
XH_OS_Mutex XH_OS_BSP_MutexCreate(void)
{
  auto *obj = new (std::nothrow) XH_OS_MutexObj;
  if (obj == nullptr) {
    return nullptr;
  }
  obj->impl = new (std::nothrow) LibXR::Mutex;
  if (obj->impl == nullptr) {
    delete obj;
    return nullptr;
  }
  return obj;
}

XH_Status XH_OS_BSP_MutexLock(XH_OS_Mutex mutex, uint32_t timeout_ms)
{
  if (mutex == nullptr || mutex->impl == nullptr) {
    return XH_STATUS_PTR_NULL;
  }

  /* LibXR 的 Mutex::Lock() 没有超时参数，有限超时用 TryLock + 让出 CPU 轮询实现。 */
  if (timeout_ms == XH_OS_WAIT_FOREVER) {
    return XhFromLibXr(mutex->impl->Lock());
  }

  uint32_t waited = 0u;
  for (;;) {
    if (mutex->impl->TryLock() == LibXR::ErrorCode::OK) {
      return XH_STATUS_OK;
    }
    if (waited >= timeout_ms) {
      return XH_STATUS_TIMEOUT;
    }
    if (XH_OS_BSP_IsRunning()) {
      LibXR::Thread::Sleep(1u);
    }
    ++waited;
  }
}

XH_Status XH_OS_BSP_MutexUnlock(XH_OS_Mutex mutex)
{
  if (mutex == nullptr || mutex->impl == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  mutex->impl->Unlock();
  return XH_STATUS_OK;
}

void XH_OS_BSP_MutexDelete(XH_OS_Mutex mutex)
{
  if (mutex == nullptr) {
    return;
  }
  if (mutex->impl != nullptr) {
    delete mutex->impl;   /* 同上：显式析构 + delete 会双重释放 */
  }
  delete mutex;
}

}  // extern "C"
