/**
 * @file    xh_os.h
 * @brief   X-HiBer OS 子系统的统一接口。
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * 结构（与 STM32 HAL 的多实现方式一致）：
 *   本头文件只声明接口，不含任何后端条件编译。
 *   实现由"后端库"提供，编译时链接其中一个：
 *     xhiber_base_os_cmsis_v2   CMSIS-RTOS V2（FreeRTOS 内核）
 *     xhiber_base_os_cmsis_v1   CMSIS-RTOS V1 语义（直接落 FreeRTOS 内核 API）
 *     xhiber_base_os_none       无 RTOS（裸机轮询）
 *   切换后端 = 换一个链接目标，业务代码与其余 X-HiBer 库零改动。
 *
 * 设计约束：
 *   - 薄封装，无虚函数、无额外堆分配；
 *   - 句柄是不透明指针，保证 ABI 在三种后端间一致；
 *   - 所有创建动作都允许在 RTOS 启动前完成后端内部登记，
 *     但真正调用 RTOS 的创建必须发生在调度器启动之前或之后由后端判断。
 */
#ifndef XH_OS_H
#define XH_OS_H

#include "xh_def.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------- */
/* 后端风格与优先级                                                          */
/* ------------------------------------------------------------------------- */
/** @brief 当前链接的 OS 后端风格。 */
typedef enum XH_OS_Style : int32_t {
  XH_OS_STYLE_NONE = 0,     /**< 无 RTOS */
  XH_OS_STYLE_CMSIS_V1 = 1, /**< CMSIS-RTOS V1 语义 */
  XH_OS_STYLE_CMSIS_V2 = 2, /**< CMSIS-RTOS V2 */
  XH_OS_STYLE_LIBXR = 3     /**< LibXR（XRobot 框架）的 OS 抽象 */
} XH_OS_Style;

/** @brief 查询后端风格（由后端库实现）。 */
XH_OS_Style XH_OS_v1_GetStyle(void);

/**
 * @brief 线程优先级，数值与 CMSIS-RTOS 对齐（Idle=1 … Realtime=48）。
 *
 * 后端映射：
 *   CMSIS_V2  直接作为 osPriority_t 使用。
 *   CMSIS_V1  按 configMAX_PRIORITIES 线性映射为 FreeRTOS 优先级，
 *             保证"低于/等于/高于"的相对顺序在任何 configMAX_PRIORITIES 下成立。
 *   NONE      忽略。
 */
typedef enum XH_OS_Priority : int32_t {
  XH_OS_PRIO_IDLE = 1,
  XH_OS_PRIO_LOW = 8,
  XH_OS_PRIO_BELOW_NORMAL = 16,
  XH_OS_PRIO_NORMAL = 24,
  XH_OS_PRIO_ABOVE_NORMAL = 32,
  XH_OS_PRIO_HIGH = 40,
  XH_OS_PRIO_REALTIME = 48
} XH_OS_Priority;

/** @brief 永久等待（NONE 后端一律按非阻塞处理）。 */
typedef enum XH_OS_Timeout : uint32_t {
  XH_OS_WAIT_FOREVER = 0xFFFFFFFFu
} XH_OS_Timeout;

/* ------------------------------------------------------------------------- */
/* 不透明句柄                                                                */
/* ------------------------------------------------------------------------- */
struct XH_OS_ThreadObj;
struct XH_OS_SemObj;
struct XH_OS_MutexObj;

typedef struct XH_OS_ThreadObj *XH_OS_Thread;
typedef struct XH_OS_SemObj *XH_OS_Sem;
typedef struct XH_OS_MutexObj *XH_OS_Mutex;

typedef void (*XH_OS_ThreadFn)(void *arg);

/* ------------------------------------------------------------------------- */
/* 配置与初始化                                                              */
/* ------------------------------------------------------------------------- */
typedef struct XH_OS_Config {
  /**
   * @brief 毫秒级 tick 源，仅 NONE 后端使用（CMSIS 后端忽略）。
   *        典型实现：HAL_GetTick。为 nullptr 时 XH_OS_v1_TickGet 恒返回 0。
   */
  uint32_t (*tick_fn)(void);
} XH_OS_Config;

/**
 * @brief 初始化 OS 抽象层。
 * @note  在 RTOS 启动前调用一次；可重复调用（幂等）。
 */
XH_Status XH_OS_v1_Init(const XH_OS_Config *cfg);

/** @brief 调度器是否已运行。 */
bool XH_OS_v1_IsRunning(void);

/* ------------------------------------------------------------------------- */
/* 时间                                                                      */
/* ------------------------------------------------------------------------- */
/** @brief 毫秒计数。 */
uint32_t XH_OS_v1_TickGet(void);

/**
 * @brief 空闲递增的周期计数（32 位，自启动起环绕）。
 *
 * 语义与精度：
 *   - Cortex-M3/M4/M7（含 ARMv8-M Mainline）上为 DWT CYCCNT，单位为 CPU 周期；
 *     本函数内部保证已使能 DEMCR.TRCENA 与 DWT.CYCCNTENA（幂等，只做一次）；
 *   - 没有硬件周期计数器的环境退化为微秒计数（单位已是微秒，
 *     换算系数 XH_OS_v1_CyclesPerUs 返回 1）。
 *
 * ISR 安全：只读寄存器 / 只读 tick，无锁，线程与 ISR 均可调用。
 *
 * @note  32 位回绕由调用方用无符号差值处理：
 *        elapsed = now - start（uint32_t 语义，回绕自动正确）。
 *        @168 MHz 约 25.6 s 回绕一次，长间隔请改用 TickGet。
 */
uint32_t XH_OS_v1_CycleCount(void);

/**
 * @brief 周期计数换算为微秒的系数：微秒 = 差值 / 本返回值。
 *
 * 取值：
 *   - 真 DWT 周期计数：SystemCoreClock / 1e6（时钟初始化前 SystemCoreClock
 *     为 0 时返回 1，并在首次读到有效时钟后固定）；
 *   - 微秒退化模式：恒为 1；
 *   - 完全无时间基准：恒为 0，调用方必须判 0（判 0 前不得做除法）。
 */
uint32_t XH_OS_v1_CyclesPerUs(void);

/** @brief 毫秒延时。NONE 后端：基于 tick_fn 忙等；无 tick 源时立即返回。 */
void XH_OS_v1_Delay(uint32_t ms);

/** @brief 让出 CPU。NONE 后端为空操作。 */
void XH_OS_v1_Yield(void);

/* ------------------------------------------------------------------------- */
/* 临界区                                                                    */
/* ------------------------------------------------------------------------- */
/**
 * @brief 进入临界区（保存并屏蔽中断），线程与 ISR 均可调用。
 * @return 令牌，必须原样传给 XH_OS_v1_CriticalExit。
 * @warning 临界区内禁止阻塞调用；单次应保持在几十微秒以内，
 *          否则会推迟 SysTick 造成 tick 丢失（见 docs/config.md）。
 */
uint32_t XH_OS_v1_CriticalEnter(void);
void XH_OS_v1_CriticalExit(uint32_t token);

/* ------------------------------------------------------------------------- */
/* 线程                                                                      */
/* ------------------------------------------------------------------------- */
typedef struct XH_OS_ThreadCfg {
  const char *name;      /**< 调试用名字，可为 nullptr */
  uint32_t stack_size;   /**< 栈字节数；0 表示使用后端默认值 */
  XH_OS_Priority priority;
  bool stack_in_ccm;     /**< 仅 CMSIS_V2 且应用提供 XH_OS_v1_AllocThreadStack 时生效 */
} XH_OS_ThreadCfg;

/**
 * @brief 创建线程。
 * @param cfg 配置；nullptr 时使用默认（名字 nullptr、栈 0、NORMAL 优先级）
 * @param fn  入口
 * @param arg 传给入口的参数
 * @param out 成功时写入线程句柄，可为 nullptr
 * @return XH_STATUS_OK / XH_STATUS_NOT_SUPPORT（NONE 后端）/ 其他错误
 */
XH_Status XH_OS_v1_ThreadCreate(const XH_OS_ThreadCfg *cfg,
                             XH_OS_ThreadFn fn,
                             void *arg,
                             XH_OS_Thread *out);

/** @brief 终止线程（含自身）。 */
XH_Status XH_OS_v1_ThreadTerminate(XH_OS_Thread thread);

/** @brief 当前线程句柄；NONE 后端返回 nullptr。 */
XH_OS_Thread XH_OS_v1_ThreadSelf(void);

/* ------------------------------------------------------------------------- */
/* 计数信号量                                                                */
/* ------------------------------------------------------------------------- */
/**
 * @brief 创建计数信号量。
 * @param initial 初值
 * @param max     上限（0 表示上限 = initial + 1，用于二值信号量习惯用法）
 */
XH_OS_Sem XH_OS_v1_SemCreate(uint32_t initial, uint32_t max);

/**
 * @brief 等待信号量。
 * @return OK / TIMEOUT / STATE_ERR
 * @note NONE 后端：非阻塞，计数为 0 时立刻返回 XH_STATUS_TIMEOUT。
 */
XH_Status XH_OS_v1_SemWait(XH_OS_Sem sem, uint32_t timeout_ms);

/** @brief 释放信号量（线程上下文）。 */
XH_Status XH_OS_v1_SemPost(XH_OS_Sem sem);

/**
 * @brief 释放信号量（ISR 上下文）。
 * @param woken 可为 nullptr；非 nullptr 时写入"是否需要上下文切换"
 * @note CMSIS_V2 后端内部由 CMSIS 处理 ISR 语义，*woken 恒写 false。
 */
XH_Status XH_OS_v1_SemPostFromISR(XH_OS_Sem sem, bool *woken);

/** @brief 查询当前计数（调试/统计用）。 */
uint32_t XH_OS_v1_SemGetCount(XH_OS_Sem sem);

void XH_OS_v1_SemDelete(XH_OS_Sem sem);

/* ------------------------------------------------------------------------- */
/* 互斥量（后端支持时带优先级继承）                                          */
/* ------------------------------------------------------------------------- */
XH_OS_Mutex XH_OS_v1_MutexCreate(void);
XH_Status XH_OS_v1_MutexLock(XH_OS_Mutex mutex, uint32_t timeout_ms);
XH_Status XH_OS_v1_MutexUnlock(XH_OS_Mutex mutex);
void XH_OS_v1_MutexDelete(XH_OS_Mutex mutex);

/* ------------------------------------------------------------------------- */
/* 线程栈供给钩子（由应用或 CCM 库提供，弱符号默认返回 nullptr）              */
/* ------------------------------------------------------------------------- */
/**
 * @brief 为需要 CCM 栈的线程分配栈内存。
 * @return 内存指针；返回 nullptr 表示交给 RTOS 自行分配。
 * @note  若返回非 nullptr，生命周期必须覆盖线程全程；由应用负责释放。
 */
void *XH_OS_v1_AllocThreadStack(uint32_t size);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XH_OS_H */
