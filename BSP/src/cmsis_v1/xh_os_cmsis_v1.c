/**
 * @file    xh_os_cmsis_v1.c
 * @brief   X-HiBer OS 子系统 —— CMSIS-RTOS V1 语义后端（直接落 FreeRTOS 内核）。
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
