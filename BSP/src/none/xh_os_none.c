/**
 * @file    xh_os_none.c
 * @brief   X-HiBer OS 子系统 —— 无 RTOS（裸机轮询）后端。
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * 语义：
 *   不创建线程；所有"等待"退化为非阻塞（立即返回 XH_STATUS_TIMEOUT）。
 *   时间基准来自 XH_OS_Config::tick_fn（典型为 HAL_GetTick）。
 *   信号量/互斥量用固定静态池实现，数量上限见文件内常量。
 */
#include "xh_os.h"
#include "xh_os_bsp.h"

/* ------------------------------------------------------------------------- */
/* 内部状态                                                                  */
/* ------------------------------------------------------------------------- */
typedef enum XH_OS_NoneLimit : uint32_t {
  XH_OS_NONE_MAX_SEMS = 8,
  XH_OS_NONE_MAX_MUTEXES = 4,
  XH_OS_NONE_MAX_SEM_COUNT = 0x7FFFFFFFu
} XH_OS_NoneLimit;

struct XH_OS_SemObj {
  uint32_t count;
  uint32_t max;
  bool used;
};

struct XH_OS_MutexObj {
  uint32_t irq_token;
  uint32_t depth;
  bool used;
};

static uint32_t (*s_tick_fn)(void);
static struct XH_OS_SemObj s_sems[XH_OS_NONE_MAX_SEMS];
static struct XH_OS_MutexObj s_mutexes[XH_OS_NONE_MAX_MUTEXES];

/* ------------------------------------------------------------------------- */
/* 风格 / 初始化                                                             */
/* ------------------------------------------------------------------------- */
XH_OS_Style XH_OS_BSP_GetStyle(void)
{
  return XH_OS_STYLE_NONE;
}

XH_Status XH_OS_BSP_Init(const XH_OS_Config *cfg)
{
  s_tick_fn = (cfg != nullptr) ? cfg->tick_fn : nullptr;
  for (uint32_t i = 0u; i < (uint32_t)XH_OS_NONE_MAX_SEMS; ++i) {
    s_sems[i].count = 0u;
    s_sems[i].max = 0u;
    s_sems[i].used = false;
  }
  for (uint32_t i = 0u; i < (uint32_t)XH_OS_NONE_MAX_MUTEXES; ++i) {
    s_mutexes[i].irq_token = 0u;
    s_mutexes[i].depth = 0u;
    s_mutexes[i].used = false;
  }
  return XH_STATUS_OK;
}

bool XH_OS_BSP_IsRunning(void)
{
  return false; /* 裸机：不存在调度器 */
}

/* ------------------------------------------------------------------------- */
/* 时间                                                                      */
/* ------------------------------------------------------------------------- */
uint32_t XH_OS_BSP_TickGet(void)
{
  return (s_tick_fn != nullptr) ? s_tick_fn() : 0u;
}

void XH_OS_BSP_Delay(uint32_t ms)
{
  if ((s_tick_fn == nullptr) || (ms == 0u)) {
    return;
  }
  uint32_t start = s_tick_fn();
  while ((s_tick_fn() - start) < ms) {
    XH_CompilerBarrier();
  }
}

void XH_OS_BSP_Yield(void)
{
  XH_CompilerBarrier();
}

/* ------------------------------------------------------------------------- */
/* 周期计数：裸机无 DWT，退化为 tick_fn 的微秒计数                            */
/* ------------------------------------------------------------------------- */
uint32_t XH_OS_BSP_CycleCount(void)
{
  /* 与 XH_OS_v1_TickGet()*1000 等价（TickGet 即本文件的 TickGet 原语）：
     计数单位已是微秒，CyclesPerUs 恒为 1。无 tick 源时恒返回 0。 */
  return XH_OS_BSP_TickGet() * 1000u;
}

uint32_t XH_OS_BSP_CyclesPerUs(void)
{
  /* 有 tick 源：微秒退化模式，换算系数恒 1；
     完全无时间基准（未提供 tick_fn）：返回 0，调用方必须判 0。 */
  return (s_tick_fn != nullptr) ? 1u : 0u;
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
/* 线程：裸机不提供                                                          */
/* ------------------------------------------------------------------------- */
XH_Status XH_OS_BSP_ThreadCreate(const XH_OS_ThreadCfg *cfg,
                             XH_OS_ThreadFn fn,
                             void *arg,
                             XH_OS_Thread *out)
{
  (void)cfg;
  (void)fn;
  (void)arg;
  if (out != nullptr) {
    *out = nullptr;
  }
  return XH_STATUS_NOT_SUPPORT;
}

XH_Status XH_OS_BSP_ThreadTerminate(XH_OS_Thread thread)
{
  (void)thread;
  return XH_STATUS_NOT_SUPPORT;
}

XH_OS_Thread XH_OS_BSP_ThreadSelf(void)
{
  return nullptr;
}

/* ------------------------------------------------------------------------- */
/* 信号量                                                                    */
/* ------------------------------------------------------------------------- */
XH_OS_Sem XH_OS_BSP_SemCreate(uint32_t initial, uint32_t max)
{
  if (max == 0u) {
    max = (initial == 0u) ? 1u : (initial + 1u);
  }
  if (initial > max) {
    return nullptr;
  }
  uint32_t token = XH_IrqSave();
  struct XH_OS_SemObj *slot = nullptr;
  for (uint32_t i = 0u; i < (uint32_t)XH_OS_NONE_MAX_SEMS; ++i) {
    if (!s_sems[i].used) {
      slot = &s_sems[i];
      break;
    }
  }
  if (slot != nullptr) {
    slot->used = true;
    slot->count = initial;
    slot->max = max;
  }
  XH_IrqRestore(token);
  return (XH_OS_Sem)slot;
}

XH_Status XH_OS_BSP_SemWait(XH_OS_Sem sem, uint32_t timeout_ms)
{
  (void)timeout_ms; /* 裸机不阻塞 */
  if (sem == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  uint32_t token = XH_IrqSave();
  XH_Status status;
  if (sem->count > 0u) {
    sem->count -= 1u;
    status = XH_STATUS_OK;
  } else {
    status = XH_STATUS_TIMEOUT;
  }
  XH_IrqRestore(token);
  return status;
}

XH_Status XH_OS_BSP_SemPost(XH_OS_Sem sem)
{
  if (sem == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  uint32_t token = XH_IrqSave();
  XH_Status status;
  if (sem->count < sem->max) {
    sem->count += 1u;
    status = XH_STATUS_OK;
  } else {
    status = XH_STATUS_FULL;
  }
  XH_IrqRestore(token);
  return status;
}

XH_Status XH_OS_BSP_SemPostFromISR(XH_OS_Sem sem, bool *woken)
{
  if (woken != nullptr) {
    *woken = false;
  }
  return XH_OS_BSP_SemPost(sem);
}

uint32_t XH_OS_BSP_SemGetCount(XH_OS_Sem sem)
{
  return (sem == nullptr) ? 0u : sem->count;
}

void XH_OS_BSP_SemDelete(XH_OS_Sem sem)
{
  if (sem == nullptr) {
    return;
  }
  uint32_t token = XH_IrqSave();
  sem->used = false;
  sem->count = 0u;
  sem->max = 0u;
  XH_IrqRestore(token);
}

/* ------------------------------------------------------------------------- */
/* 互斥量：裸机等价于"可嵌套中断屏蔽"                                        */
/* ------------------------------------------------------------------------- */
XH_OS_Mutex XH_OS_BSP_MutexCreate(void)
{
  uint32_t token = XH_IrqSave();
  struct XH_OS_MutexObj *slot = nullptr;
  for (uint32_t i = 0u; i < (uint32_t)XH_OS_NONE_MAX_MUTEXES; ++i) {
    if (!s_mutexes[i].used) {
      slot = &s_mutexes[i];
      break;
    }
  }
  if (slot != nullptr) {
    slot->used = true;
    slot->depth = 0u;
    slot->irq_token = 0u;
  }
  XH_IrqRestore(token);
  return (XH_OS_Mutex)slot;
}

XH_Status XH_OS_BSP_MutexLock(XH_OS_Mutex mutex, uint32_t timeout_ms)
{
  (void)timeout_ms;
  if (mutex == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  if (mutex->depth == 0u) {
    mutex->irq_token = XH_IrqSave();
  }
  mutex->depth += 1u;
  return XH_STATUS_OK;
}

XH_Status XH_OS_BSP_MutexUnlock(XH_OS_Mutex mutex)
{
  if (mutex == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  if (mutex->depth == 0u) {
    return XH_STATUS_STATE_ERR;
  }
  mutex->depth -= 1u;
  if (mutex->depth == 0u) {
    XH_IrqRestore(mutex->irq_token);
  }
  return XH_STATUS_OK;
}

void XH_OS_BSP_MutexDelete(XH_OS_Mutex mutex)
{
  if (mutex == nullptr) {
    return;
  }
  if (mutex->depth != 0u) {
    XH_IrqRestore(mutex->irq_token);
    mutex->depth = 0u;
  }
  mutex->used = false;
}
