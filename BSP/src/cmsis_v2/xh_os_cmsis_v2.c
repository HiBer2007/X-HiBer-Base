/**
 * @file    xh_os_cmsis_v2.c
 * @brief   X-HiBer OS 子系统 —— CMSIS-RTOS V2 后端（FreeRTOS 内核）。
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
