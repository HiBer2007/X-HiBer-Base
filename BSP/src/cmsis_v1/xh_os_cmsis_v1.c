/**
 * @file    xh_os_cmsis_v1.c
 * @brief   X-HiBer OS 子系统 —— CMSIS-RTOS V1 语义后端（直接落 FreeRTOS 内核）。
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * 为什么不用 osThreadCreate 等 V1 API：
 *   CubeMX 生成的 CMSIS_V1 工程会链接 cmsis_os.c，但 CMSIS_V2 工程里
 *   cmsis_os.h 只是给旧代码用的兼容声明、没有对应实现。直接调用 FreeRTOS
 *   内核 API 可保证在两类工程里都不缺符号，语义与 CMSIS-RTOS V1 一致
 *   （线程/计数信号量/互斥量/延时/Yield），只是没有 CMSIS 的毫秒封装。
 *
 * 优先级：XH_OS_Priority 的 1..48 线性映射到 0..configMAX_PRIORITIES-1，
 *         保证"低于/等于/高于"的相对关系在任何配置下都成立。
 */
#include "xh_os.h"
#include "xh_os_bsp.h"

#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

/* DWT 周期计数需要 CMSIS 设备头（DWT / CoreDebug / SystemCoreClock）。
   CubeMX 工程惯例把 CMSIS_device_header 宏定义在 FreeRTOSConfig.h
   （上方 FreeRTOS.h 已把它引入），其他工程可用同名编译宏指定；
   取不到该宏时按 ARMv7-M 架构固定地址直访（DWT/DEMCR 是内核架构寄存器，
   与厂商无关），SystemCoreClock 用 CMSIS 标准声明兜底。 */
#ifdef CMSIS_device_header
#include CMSIS_device_header
#endif

/* ------------------------------------------------------------------------- */
/* 句柄互转                                                                  */
/* ------------------------------------------------------------------------- */
static inline XH_OS_Thread xh_thread_from_handle(TaskHandle_t h)
{
  return (XH_OS_Thread)h;
}

static inline TaskHandle_t xh_thread_to_handle(XH_OS_Thread thread)
{
  return (TaskHandle_t)thread;
}

static inline XH_OS_Sem xh_sem_from_handle(SemaphoreHandle_t h)
{
  return (XH_OS_Sem)h;
}

static inline SemaphoreHandle_t xh_sem_to_handle(XH_OS_Sem sem)
{
  return (SemaphoreHandle_t)sem;
}

static inline XH_OS_Mutex xh_mutex_from_handle(SemaphoreHandle_t h)
{
  return (XH_OS_Mutex)h;
}

static inline SemaphoreHandle_t xh_mutex_to_handle(XH_OS_Mutex mutex)
{
  return (SemaphoreHandle_t)mutex;
}

/* ------------------------------------------------------------------------- */
/* 风格 / 初始化                                                             */
/* ------------------------------------------------------------------------- */
XH_OS_Style XH_OS_BSP_GetStyle(void)
{
  return XH_OS_STYLE_CMSIS_V1;
}

XH_Status XH_OS_BSP_Init(const XH_OS_Config *cfg)
{
  (void)cfg; /* FreeRTOS 提供时间基准 */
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
  return (uint32_t)xTaskGetTickCount();
}

void XH_OS_BSP_Delay(uint32_t ms)
{
  if (ms == 0u) {
    return;
  }
  if (XH_OS_BSP_IsRunning()) {
    vTaskDelay(pdMS_TO_TICKS(ms));
  }
  /* 调度器未启动时 vTaskDelay 会触发断言，这里静默返回 */
}

void XH_OS_BSP_Yield(void)
{
  if (XH_OS_BSP_IsRunning()) {
    taskYIELD();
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
/** @brief XH 优先级 → FreeRTOS 优先级（0 .. configMAX_PRIORITIES-1）。 */
static UBaseType_t xh_v1_priority(XH_OS_Priority priority)
{
  int32_t value = (int32_t)priority;
  if (value < (int32_t)XH_OS_PRIO_IDLE) {
    value = (int32_t)XH_OS_PRIO_IDLE;
  } else if (value > (int32_t)XH_OS_PRIO_REALTIME) {
    value = (int32_t)XH_OS_PRIO_REALTIME;
  }
  const uint32_t span = (uint32_t)(configMAX_PRIORITIES - 1);
  const uint32_t normalized = (uint32_t)(value - (int32_t)XH_OS_PRIO_IDLE);
  return (UBaseType_t)((normalized * span) / ((uint32_t)XH_OS_PRIO_REALTIME - 1u));
}

XH_Status XH_OS_BSP_ThreadCreate(const XH_OS_ThreadCfg *cfg,
                             XH_OS_ThreadFn fn,
                             void *arg,
                             XH_OS_Thread *out)
{
  if (fn == nullptr) {
    return XH_STATUS_ARG_ERR;
  }

  uint32_t stack_bytes = (cfg != nullptr) ? cfg->stack_size : 0u;
  if (stack_bytes == 0u) {
    stack_bytes = configMINIMAL_STACK_SIZE * sizeof(StackType_t);
  }
  const uint16_t stack_words = (uint16_t)((stack_bytes + sizeof(StackType_t) - 1u) /
                                          sizeof(StackType_t));
  const XH_OS_Priority prio =
      (cfg != nullptr) ? cfg->priority : XH_OS_PRIO_NORMAL;
  const char *name = (cfg != nullptr) ? cfg->name : nullptr;

  TaskHandle_t handle = nullptr;
  const BaseType_t rc = xTaskCreate((TaskFunction_t)fn,
                                    name,
                                    stack_words,
                                    arg,
                                    xh_v1_priority(prio),
                                    &handle);
  if (rc != pdPASS) {
    return XH_STATUS_NO_MEM;
  }
  if (out != nullptr) {
    *out = xh_thread_from_handle(handle);
  }
  return XH_STATUS_OK;
}

XH_Status XH_OS_BSP_ThreadTerminate(XH_OS_Thread thread)
{
  TaskHandle_t handle = xh_thread_to_handle(thread);
  if (handle == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  if (handle == xTaskGetCurrentTaskHandle()) {
    vTaskDelete(nullptr); /* 删除自身后不会返回 */
    return XH_STATUS_OK;
  }
  vTaskDelete(handle);
  return XH_STATUS_OK;
}

XH_OS_Thread XH_OS_BSP_ThreadSelf(void)
{
  return xh_thread_from_handle(xTaskGetCurrentTaskHandle());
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
  SemaphoreHandle_t handle;
  if (max == 1u) {
    handle = xSemaphoreCreateBinary();
    if ((handle != nullptr) && (initial == 1u)) {
      (void)xSemaphoreGive(handle);
    }
  } else {
    handle = xSemaphoreCreateCounting((UBaseType_t)max, (UBaseType_t)initial);
  }
  return xh_sem_from_handle(handle);
}

XH_Status XH_OS_BSP_SemWait(XH_OS_Sem sem, uint32_t timeout_ms)
{
  SemaphoreHandle_t handle = xh_sem_to_handle(sem);
  if (handle == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  TickType_t ticks;
  if (timeout_ms == (uint32_t)XH_OS_WAIT_FOREVER) {
    ticks = portMAX_DELAY;
  } else {
    ticks = pdMS_TO_TICKS(timeout_ms);
  }
  return (xSemaphoreTake(handle, ticks) == pdTRUE) ? XH_STATUS_OK : XH_STATUS_TIMEOUT;
}

XH_Status XH_OS_BSP_SemPost(XH_OS_Sem sem)
{
  SemaphoreHandle_t handle = xh_sem_to_handle(sem);
  if (handle == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  return (xSemaphoreGive(handle) == pdTRUE) ? XH_STATUS_OK : XH_STATUS_FULL;
}

XH_Status XH_OS_BSP_SemPostFromISR(XH_OS_Sem sem, bool *woken)
{
  SemaphoreHandle_t handle = xh_sem_to_handle(sem);
  if (handle == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  BaseType_t higher_priority_task_woken = pdFALSE;
  const BaseType_t rc = xSemaphoreGiveFromISR(handle, &higher_priority_task_woken);
  const bool need_switch = (higher_priority_task_woken != pdFALSE);
  if (woken != nullptr) {
    *woken = need_switch;
  }
  portYIELD_FROM_ISR(higher_priority_task_woken);
  return (rc == pdTRUE) ? XH_STATUS_OK : XH_STATUS_FULL;
}

uint32_t XH_OS_BSP_SemGetCount(XH_OS_Sem sem)
{
  SemaphoreHandle_t handle = xh_sem_to_handle(sem);
  return (handle == nullptr) ? 0u : (uint32_t)uxSemaphoreGetCount(handle);
}

void XH_OS_BSP_SemDelete(XH_OS_Sem sem)
{
  SemaphoreHandle_t handle = xh_sem_to_handle(sem);
  if (handle != nullptr) {
    vSemaphoreDelete(handle);
  }
}

/* ------------------------------------------------------------------------- */
/* 互斥量（FreeRTOS 互斥量自带优先级继承）                                   */
/* ------------------------------------------------------------------------- */
XH_OS_Mutex XH_OS_BSP_MutexCreate(void)
{
  return xh_mutex_from_handle(xSemaphoreCreateMutex());
}

XH_Status XH_OS_BSP_MutexLock(XH_OS_Mutex mutex, uint32_t timeout_ms)
{
  SemaphoreHandle_t handle = xh_mutex_to_handle(mutex);
  if (handle == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  TickType_t ticks;
  if (timeout_ms == (uint32_t)XH_OS_WAIT_FOREVER) {
    ticks = portMAX_DELAY;
  } else {
    ticks = pdMS_TO_TICKS(timeout_ms);
  }
  return (xSemaphoreTake(handle, ticks) == pdTRUE) ? XH_STATUS_OK : XH_STATUS_TIMEOUT;
}

XH_Status XH_OS_BSP_MutexUnlock(XH_OS_Mutex mutex)
{
  SemaphoreHandle_t handle = xh_mutex_to_handle(mutex);
  if (handle == nullptr) {
    return XH_STATUS_PTR_NULL;
  }
  return (xSemaphoreGive(handle) == pdTRUE) ? XH_STATUS_OK : XH_STATUS_STATE_ERR;
}

void XH_OS_BSP_MutexDelete(XH_OS_Mutex mutex)
{
  SemaphoreHandle_t handle = xh_mutex_to_handle(mutex);
  if (handle != nullptr) {
    vSemaphoreDelete(handle);
  }
}
