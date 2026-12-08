/**
 * @file    xh_os.hpp
 * @brief   X-HiBer-OS 的权威接口（C++）。
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * 这是**默认接口**：用户与其余 X-HiBer 库都直接用这里的类。
 * `xh_os.h` 里的 C 函数是浅封装兼容层，转调这些类，供 C 工程使用。
 *
 * 约定：
 *   - 无虚函数、无异常、无 RTTI、无动态分配；
 *   - 对象即实例，句柄内嵌在对象里；
 *   - 后端（cmsis_v2 / cmsis_v1 / none）由链接期选择，本接口不感知。
 */
#ifndef XH_OS_HPP
#define XH_OS_HPP

#include "xh_os.h"

namespace XH {
namespace OS {
/** @brief 当前默认 API 版本；将来加 v2 时把 inline 从 v1 换成 v2 即可切换默认版本。 */
inline namespace v1 {

/** @brief 时间基准与延时。 */
class Time {
 public:
  /** @brief 毫秒计数（自启动起，32 位环绕）。 */
  static uint32_t Millis();
  /** @brief 周期计数（自启动起，32 位环绕；ISR 安全，语义见 XH_OS_v1_CycleCount）。 */
  static uint32_t Cycles();
  /** @brief 微秒换算系数：微秒 = Cycles 差值 / 本值；无时间基准返回 0。 */
  static uint32_t CyclesPerUs();
  /** @brief 毫秒延时。 */
  static void Delay(uint32_t ms);
  /** @brief 让出 CPU。 */
  static void Yield();
};

/** @brief 临界区：屏蔽中断，令牌必须原样传回。 */
class Critical {
 public:
  static uint32_t Enter();
  static void Exit(uint32_t token);

  /** @brief RAII 守卫，作用域结束自动退出。 */
  class Guard {
   public:
    Guard() : token_(Enter()) {}
    ~Guard() { Exit(token_); }
    Guard(const Guard &) = delete;
    Guard &operator=(const Guard &) = delete;

   private:
    uint32_t token_;
  };
};

/** @brief 线程。 */
class Thread {
 public:
  Thread() = default;
  explicit Thread(XH_OS_Thread handle) : handle_(handle) {}

  /** @brief 创建并启动线程。 */
  XH_Status Create(const char *name, XH_OS_ThreadFn fn, void *arg,
                   uint32_t stack_size = 0u,
                   XH_OS_Priority priority = XH_OS_PRIO_NORMAL);

  /** @brief 终止线程（含自身）。 */
  XH_Status Terminate();

  /** @brief 底层不透明句柄。 */
  XH_OS_Thread Handle() const { return handle_; }

  /** @brief 当前线程对象；无 RTOS 后端返回空对象。 */
  static Thread Self();

 private:
  XH_OS_Thread handle_ = nullptr;
};

/** @brief 计数信号量。 */
class Semaphore {
 public:
  Semaphore() = default;
  explicit Semaphore(XH_OS_Sem handle) : handle_(handle) {}
  /* 不提供析构：句柄可能被多处持有，销毁必须显式 Delete()。
     若在这里自动删，C 兼容层创建后返回句柄会立刻变成悬空。 */

  /** @brief 创建；max 为 0 表示上限 = initial + 1。 */
  XH_Status Create(uint32_t initial, uint32_t max = 0u);
  XH_Status Wait(uint32_t timeout_ms);
  XH_Status Post();
  XH_Status PostFromISR(bool *woken = nullptr);
  uint32_t Count() const;
  void Delete();

  XH_OS_Sem Handle() const { return handle_; }

 private:
  XH_OS_Sem handle_ = nullptr;
};

/** @brief 互斥量（后端支持时带优先级继承）。 */
class Mutex {
 public:
  Mutex() = default;
  explicit Mutex(XH_OS_Mutex handle) : handle_(handle) {}
  /* 同上：不自动销毁，显式 Delete()。 */

  XH_Status Create();
  XH_Status Lock(uint32_t timeout_ms);
  XH_Status Unlock();
  void Delete();

  XH_OS_Mutex Handle() const { return handle_; }

 private:
  XH_OS_Mutex handle_ = nullptr;
};

/** @brief 子系统初始化与状态。 */
class System {
 public:
  /** @brief 初始化（RTOS 启动前调用一次，幂等）。 */
  static XH_Status Init(const XH_OS_Config *cfg = nullptr);
  /** @brief 当前链接的后端风格。 */
  static XH_OS_Style Style();
  /** @brief 调度器是否已运行。 */
  static bool IsRunning();
};

}  // namespace v1
}  // namespace OS
}  // namespace XH

#endif /* XH_OS_HPP */
