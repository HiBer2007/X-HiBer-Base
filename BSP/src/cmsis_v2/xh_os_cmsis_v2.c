/**
 * @file    xh_os_cmsis_v2.c
 * @brief   X-HiBer OS 子系统 —— CMSIS-RTOS V2 后端（FreeRTOS 内核）。
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * 说明：
 *   - 直接调用 cmsis_os2.h 定义的 API，工程需提供 cmsis_os2.c 与 FreeRTOS；
 *   - 句柄即 CMSIS 返回的不透明指针，本文件原样透传；
 *   - 临界区统一用 PRIMASK 保存/关闭，线程与 ISR 语义一致。
 */
#include "xh_os.h"
#include "xh_os_bsp.h"

#include <string.h>

#include "cmsis_os2.h"

/* DWT 周期计数需要 CMSIS 设备头（DWT / CoreDebug / SystemCoreClock）。
   cmsis_os2.h 本身不引入设备头；FreeRTOSConfig.h（经 FreeRTOS.h 引入）
   按 CubeMX 工程惯例定义 CMSIS_device_header 宏，宿主工程本就链接
   FreeRTOS（cmsis_os2.c 同样包含它），这里沿用同一条引入路径。
   取不到该宏时按 ARMv7-M 架构固定地址直访（见下方周期计数小节）。 */
#include "FreeRTOS.h"
#ifdef CMSIS_device_header
#include CMSIS_device_header
#endif

/* 用于把 void* 句柄与不透明结构指针互转（不 dereference）。 */
static inline XH_OS_Thread xh_thread_from_id(osThreadId_t id)
{
  return (XH_OS_Thread)id;
}

static inline osThreadId_t xh_thread_to_id(XH_OS_Thread thread)
{
  return (osThreadId_t)thread;
}

static inline XH_OS_Sem xh_sem_from_id(osSemaphoreId_t id)
{
  return (XH_OS_Sem)id;
}

static inline osSemaphoreId_t xh_sem_to_id(XH_OS_Sem sem)
{
  return (osSemaphoreId_t)sem;
}

static inline XH_OS_Mutex xh_mutex_from_id(osMutexId_t id)
{
  return (XH_OS_Mutex)id;
}

static inline osMutexId_t xh_mutex_to_id(XH_OS_Mutex mutex)
{
  return (osMutexId_t)mutex;
}

/** @brief osStatus_t → XH_Status。 */
static XH_Status xh_status_from_os(osStatus_t status)
{
  switch (status) {
    case osOK:              return XH_STATUS_OK;
    case osErrorTimeout:    return XH_STATUS_TIMEOUT;
    case osErrorResource:   return XH_STATUS_TIMEOUT;
    case osErrorParameter:  return XH_STATUS_ARG_ERR;
    case osErrorNoMemory:   return XH_STATUS_NO_MEM;
    case osErrorISR:        return XH_STATUS_STATE_ERR;
    case osError:           return XH_STATUS_FAILED;
    default:                return XH_STATUS_FAILED;
  }
}

/* ------------------------------------------------------------------------- */
/* 风格 / 初始化                                                             */
/* ------------------------------------------------------------------------- */
XH_OS_Style XH_OS_BSP_GetStyle(void)
{
  return XH_OS_STYLE_CMSIS_V2;
}

XH_Status XH_OS_BSP_Init(const XH_OS_Config *cfg)
{
  (void)cfg; /* CMSIS 后端的时间基准由内核提供 */
  return XH_STATUS_OK;
}

bool XH_OS_BSP_IsRunning(void)
{
  return osKernelGetState() == osKernelRunning;
}

/* ------------------------------------------------------------------------- */
/* 时间                                                                      */
/* ------------------------------------------------------------------------- */
uint32_t XH_OS_BSP_TickGet(void)
{
  return (uint32_t)osKernelGetTickCount();
}

void XH_OS_BSP_Delay(uint32_t ms)
{
  if (ms == 0u) {
    return;
  }
  if (XH_OS_BSP_IsRunning()) {
    (void)osDelay(ms);
  }
  /* 调度器未启动时无法阻塞延时：调用方应使用 HAL_Delay 或轮询 */
}

void XH_OS_BSP_Yield(void)
{
  if (XH_OS_BSP_IsRunning()) {
    (void)osThreadYield();
  }
}

/* ------------------------------------------------------------------------- */
/* 周期计数（DWT CYCCNT）                                                     */
/* ------------------------------------------------------------------------- */
/*
 * DWT CYCCNT 存在于 ARMv7-M（Cortex-M3/M4/M7）与 ARMv8-M Mainline；
 * Cortex-M0/M0+ 及非 ARM 环境没有该计数器，按公开 API 契约退化为微秒计数。
 * __ARM_ARCH_xM__ 由目标编译器预定义（armclang / GCC），无需任何头文件。
 */
#if defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__) || \
    defined(__ARM_ARCH_8M_MAIN__)
#define XH_OS_DWT_CYCCNT 1

#if !defined(CMSIS_device_header)
/* 无设备头：按 ARMv7-M 架构地址直访（与 CMSIS 的 DWT/CoreDebug 完全同址）。 */
#define XH_OS_DWT_CTRL_REG (*(volatile uint32_t *)0xE0001000u)
#define XH_OS_DWT_CYCCNT_REG (*(volatile uint32_t *)0xE0001004u)
#define XH_OS_DEMCR_REG (*(volatile uint32_t *)0xE000EDFCu)
#define XH_OS_DWT_CYCCNTENA (1u << 0)
#define XH_OS_DEMCR_TRCENA (1u << 24)
/* CMSIS 标准符号，由 system_<device>.c 定义，不依赖设备头声明。 */
extern uint32_t SystemCoreClock;
#endif

/** @brief 幂等使能标志：DEMCR.TRCENA / DWT.CYCCNTENA 只在本文件置位一次。 */
static volatile bool s_dwt_enabled = false;

static void xh_dwt_enable_once(void)
{
#ifdef CMSIS_device_header
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0u;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
#else
  XH_OS_DEMCR_REG |= XH_OS_DEMCR_TRCENA;
  XH_OS_DWT_CYCCNT_REG = 0u;
  XH_OS_DWT_CTRL_REG |= XH_OS_DWT_CYCCNTENA;
#endif
}

static uint32_t xh_dwt_read(void)
{
#ifdef CMSIS_device_header
  return DWT->CYCCNT;
#else
  return XH_OS_DWT_CYCCNT_REG;
#endif
}

#else /* 无 DWT：微秒退化 */
#define XH_OS_DWT_CYCCNT 0
#endif

uint32_t XH_OS_BSP_CycleCount(void)
{
#if XH_OS_DWT_CYCCNT
  if (!s_dwt_enabled) {
    /* 首次调用才使能；XH_IrqSave 在线程与 ISR 内语义一致，
       双重检查保证并发首个调用也只执行一次使能动作。 */
    const uint32_t token = XH_IrqSave();
    if (!s_dwt_enabled) {
      xh_dwt_enable_once();
      s_dwt_enabled = true;
    }
    XH_IrqRestore(token);
  }
  return xh_dwt_read();
#else
  /* 退化模式：计数单位已是微秒（CyclesPerUs 恒为 1）。 */
  return XH_OS_BSP_TickGet() * 1000u;
#endif
}

uint32_t XH_OS_BSP_CyclesPerUs(void)
{
#if XH_OS_DWT_CYCCNT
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
  return 1u;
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

  osThreadAttr_t attr;
  memset(&attr, 0, sizeof(attr));

  if (cfg != nullptr) {
    attr.name = cfg->name;
    attr.priority = (osPriority_t)cfg->priority;
    if (cfg->stack_size != 0u) {
      attr.stack_size = cfg->stack_size;
      if (cfg->stack_in_ccm) {
        void *stack = XH_OS_v1_AllocThreadStack(cfg->stack_size);
        if (stack != nullptr) {
          attr.stack_mem = (uint32_t *)stack;
          /* CMSIS-RTOS2 的 osThreadNew 只有在同时提供 cb_mem/cb_size 时
             才走静态创建路径；只给 stack_mem 会直接返回 NULL（线程根本建不起来）。
             这里给一个足够大的静态控制块。 */
          static uint32_t s_ccm_cb[64]; /* 256 B，足够容纳 osThread_t */
          attr.cb_mem = s_ccm_cb;
          attr.cb_size = sizeof(s_ccm_cb);
        }
      }
    }
  } else {
    attr.priority = (osPriority_t)XH_OS_PRIO_NORMAL;
  }

  osThreadId_t id = osThreadNew((osThreadFunc_t)fn, arg, &attr);
  if (id == nullptr) {
    return XH_STATUS_NO_MEM;
  }
  if (out != nullptr) {
    *out = xh_thread_from_id(id);
  }
  return XH_STATUS_OK;
}

XH_Status XH_OS_BSP_ThreadTerminate(XH_OS_Thread thread)
{
  return xh_status_from_os(osThreadTerminate(xh_thread_to_id(thread)));
}

XH_OS_Thread XH_OS_BSP_ThreadSelf(void)
{
  return xh_thread_from_id(osThreadGetId());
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
  osSemaphoreId_t id = osSemaphoreNew(max, initial, nullptr);
  return xh_sem_from_id(id);
}

XH_Status XH_OS_BSP_SemWait(XH_OS_Sem sem, uint32_t timeout_ms)
{
  if (sem == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  if (!XH_OS_BSP_IsRunning()) {
    /* 调度器未启动：退化为非阻塞查计数 */
    return (osSemaphoreGetCount(xh_sem_to_id(sem)) > 0u)
               ? ((osSemaphoreAcquire(xh_sem_to_id(sem), 0u) == osOK) ? XH_STATUS_OK
                                                                     : XH_STATUS_TIMEOUT)
               : XH_STATUS_TIMEOUT;
  }
  return xh_status_from_os(osSemaphoreAcquire(xh_sem_to_id(sem), timeout_ms));
}

XH_Status XH_OS_BSP_SemPost(XH_OS_Sem sem)
{
  if (sem == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  return xh_status_from_os(osSemaphoreRelease(xh_sem_to_id(sem)));
}

XH_Status XH_OS_BSP_SemPostFromISR(XH_OS_Sem sem, bool *woken)
{
  if (woken != nullptr) {
    *woken = false; /* CMSIS-RTOS V2 在 ISR 内自行处理 PendSV */
  }
  if (sem == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  return xh_status_from_os(osSemaphoreRelease(xh_sem_to_id(sem)));
}

uint32_t XH_OS_BSP_SemGetCount(XH_OS_Sem sem)
{
  return (sem == nullptr) ? 0u : (uint32_t)osSemaphoreGetCount(xh_sem_to_id(sem));
}

void XH_OS_BSP_SemDelete(XH_OS_Sem sem)
{
  if (sem != nullptr) {
    (void)osSemaphoreDelete(xh_sem_to_id(sem));
  }
}

/* ------------------------------------------------------------------------- */
/* 互斥量                                                                    */
/* ------------------------------------------------------------------------- */
XH_OS_Mutex XH_OS_BSP_MutexCreate(void)
{
  return xh_mutex_from_id(osMutexNew(nullptr));
}

XH_Status XH_OS_BSP_MutexLock(XH_OS_Mutex mutex, uint32_t timeout_ms)
{
  if (mutex == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  return xh_status_from_os(osMutexAcquire(xh_mutex_to_id(mutex), timeout_ms));
}

XH_Status XH_OS_BSP_MutexUnlock(XH_OS_Mutex mutex)
{
  if (mutex == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  return xh_status_from_os(osMutexRelease(xh_mutex_to_id(mutex)));
}

void XH_OS_BSP_MutexDelete(XH_OS_Mutex mutex)
{
  if (mutex != nullptr) {
    (void)osMutexDelete(xh_mutex_to_id(mutex));
  }
}
