# 快速上手

从零把 X-HiBer-OS 集成进一个固件工程的完整步骤。示例以默认的 CMSIS-RTOS V2 后端为主线，最后给出切换到其他三个后端的差异点。

## 前置条件

- 工具链支持 **C23 与 C++17**（选 `libxr` 后端时需 C++20）；CMake ≥ 3.20。
- 宿主工程已包含所选后端的依赖：`cmsis_v2` / `cmsis_v1` 需 FreeRTOS（`cmsis_v2` 另需 `cmsis_os2.c`）；`none` 无依赖；`libxr` 需 LibXR 源码树。
- 若使用 STM32CubeMX 生成工程，库名为 `stm32cubemx` 的 CMake 目标存在时，本库后端会自动以 `PRIVATE` 链接它，继承其头文件路径与编译宏，无需手工传递。

## 第一步：以 submodule 引入

```bash
git submodule add <本仓库地址> submodules/X-HiBer-OS
git submodule update --init --recursive
```

## 第二步：CMake 接入

在宿主 `CMakeLists.txt` 中（`add_subdirectory` 越早越好，务必早于任何引用 `xhiber_os` 的目标）：

```cmake
set(XH_OS_BACKEND "cmsis_v2" CACHE STRING "" FORCE)
add_subdirectory(submodules/X-HiBer-OS)

target_link_libraries(app PRIVATE xhiber_os)
```

要点：

- 业务与其余 X-HiBer 库**只链接聚合目标 `xhiber_os`**（别名 `XH::os`）。不要直接链接 `xhiber_os_interface` / `xhiber_os_bsp`，它们是内部目标。
- `set(... CACHE STRING "" FORCE)` 放在 `add_subdirectory` 之前；`XH_OS_BACKEND` 的合法取值为 `none` / `cmsis_v1` / `cmsis_v2` / `libxr`，非法取值在配置期直接 `FATAL_ERROR`。
- 全部缓存变量（`XH_OS_LIB_TYPE`、`XH_LIBXR_*` 等）见 [config.md](config.md) 与 [integration.md](integration.md)。

## 第三步：初始化与最小线程

C++ 工程（`#include "xh_os.hpp"`，命名空间 `XH::OS::v1`）：

```cpp
#include "cmsis_os2.h"
#include "xh_os.hpp"

static XH::OS::Semaphore s_events;

static void Worker(void *arg) {
  (void)arg;
  for (;;) {
    if (s_events.Wait(XH_OS_WAIT_FOREVER) != XH_STATUS_OK) {
      continue;
    }
    XH::OS::Time::Delay(1u);   /* 事件处理示意 */
  }
}

int main(void) {
  HAL_Init();
  SystemClock_Config();

  osKernelInitialize();
  XH::OS::System::Init();      /* 调度器启动前调用；幂等，可重复 */
  s_events.Create(0u);         /* max=0 → 上限 = initial+1 */

  XH::OS::Thread worker;
  const XH_Status st = worker.Create("worker", Worker, nullptr,
                                     0u,            /* 栈：0 = 后端默认值 */
                                     XH_OS_PRIO_NORMAL);
  if (XH_Base_StatusIsError(st)) {
    /* 创建失败处理，例如 Error_Handler() */
  }

  osKernelStart();
  for (;;) { /* 不会到达 */ }
}
```

纯 C 编译单元（`#include "xh_os.h"`，函数前缀 `XH_OS_v1_*`）：

```c
#include "xh_os.h"

static XH_OS_Sem s_events;

static void Worker(void *arg) {
  (void)arg;
  for (;;) {
    if (XH_OS_v1_SemWait(s_events, XH_OS_WAIT_FOREVER) != XH_STATUS_OK) {
      continue;
    }
    XH_OS_v1_Delay(1u);
  }
}

int main(void) {
  XH_OS_ThreadCfg cfg = {"worker", 0u, XH_OS_PRIO_NORMAL, false};
  XH_OS_Thread worker;

  osKernelInitialize();
  XH_OS_v1_Init(NULL);
  s_events = XH_OS_v1_SemCreate(0u, 0u);
  if (XH_OS_v1_ThreadCreate(&cfg, Worker, NULL, &worker) != XH_STATUS_OK) {
    Error_Handler();
  }
  osKernelStart();
  for (;;) {}
}
```

初始化时序规则：

1. `XH::OS::System::Init()` / `XH_OS_v1_Init()` 在**调度器启动前**调用一次（重复调用安全）；`cfg` 传 `nullptr` 用缺省配置。
2. 线程、信号量、互斥量的创建可在调度器启动前完成（cmsis_v2 后端在调度器未启动时 `SemWait` 自动退化为非阻塞查计数）。
3. 线程入口统一为 `void (*)(void *)`。

## 第四步：构建

正常执行宿主工程构建即可。本库对 GCC/Clang 追加 `-Wall -Wextra`，C 标准固定 C23、C++ 标准固定 C++17（`C_STANDARD_REQUIRED` / `CXX_STANDARD_REQUIRED` 均为 ON），不需要宿主工程额外设置。

## 中断里投递信号量

ISR 内**只能**用 `PostFromISR`，不要用线程版 `Post`：

```c
void EXTI0_IRQHandler(void) {
  HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_0);
  (void)XH_OS_v1_SemPostFromISR(s_events, NULL);   /* woken 可为 NULL */
}
```

cmsis_v1 后端内部自行执行 `portYIELD_FROM_ISR` 并在 `woken` 非空时写入真实切换需求；其余后端 `*woken` 恒为 `false`（切换由框架内部处理）。完整 ISR 规则表见 [api.md](api.md)。

## 切换后端

只改 CMake 变量，业务代码不动：

| 目标环境 | CMake 写法 | 必须知道的差异 |
|---|---|---|
| 裸机轮询 | `set(XH_OS_BACKEND "none" CACHE STRING "" FORCE)` | `Init` 时必须给 `XH_OS_Config::tick_fn`（如 `HAL_GetTick`），否则时间函数恒 0；信号量池 8 个、互斥量池 4 个；`ThreadCreate` 返回 `XH_STATUS_NOT_SUPPORT`；所有等待非阻塞 |
| CMSIS-RTOS V1 工程 | `set(XH_OS_BACKEND "cmsis_v1" CACHE STRING "" FORCE)` | 后端直连 FreeRTOS 内核 API（`xTaskCreate` 等），不依赖 `cmsis_os.c`；优先级按 `configMAX_PRIORITIES` 线性映射 |
| CMSIS-RTOS V2 工程（默认） | `set(XH_OS_BACKEND "cmsis_v2" CACHE STRING "" FORCE)` | 需 `cmsis_os2.c`；唯一支持 `stack_in_ccm` 的后端 |
| LibXR | 先 `add_subdirectory` LibXR，再 `set(XH_OS_BACKEND "libxr" CACHE STRING "" FORCE)` + `XH_LIBXR_DIR` | LibXR 必须在本库之前加入构建；要求 `configTICK_RATE_HZ == 1000`；`stack_in_ccm` 不生效；C++20 |

none 后端最小初始化：

```c
static uint32_t GetTickMs(void) { return HAL_GetTick(); }

int main(void) {
  HAL_Init();
  SystemClock_Config();

  const XH_OS_Config cfg = { .tick_fn = GetTickMs };
  XH_OS_v1_Init(&cfg);

  for (;;) {
    XH_OS_v1_Yield();          /* 裸机后端：编译器屏障，空操作 */
    /* 主循环轮询 */
  }
}
```

libxr 后端完整接入步骤见 [integration.md](integration.md)。

## 常见问题

| 现象 | 原因 | 处理 |
|---|---|---|
| 链接报 `xhiber_os` 目标不存在 | 忘记 `add_subdirectory(submodules/X-HiBer-OS)` | 在引用它的目标之前加入 |
| `ThreadCreate` 返回 `XH_STATUS_NOT_SUPPORT` | `XH_OS_BACKEND=none`，裸机后端不提供线程 | 换 RTOS 后端，或改为轮询架构 |
| `TickGet` 恒为 0、`Delay` 不等待 | none 后端未提供 `tick_fn` | `Init` 时传入 `XH_OS_Config{ .tick_fn = HAL_GetTick }` |
| libxr 后端配置期报找不到 `XH_LIBXR_DIR` 或目标 `xr` | LibXR 未先于本库 `add_subdirectory`，或路径不含 `src/libxr.hpp` | 先 `add_subdirectory(<path>/libxr libxr)`，再设 `XH_LIBXR_DIR`；目标名不同则改 `XH_LIBXR_TARGET` |
| 调度器启动前 `Delay` 不生效 | cmsis_v1 / cmsis_v2 / libxr 后端在调度器未运行时静默返回 | 该阶段用 `HAL_Delay` 或轮询 `TickGet` |
| 互斥量在 ISR 内 `Lock` 后死机 | 阻塞 / 内核调度类调用禁止进 ISR | ISR 内只允许 `PostFromISR`、临界区、只读查询，见 [api.md](api.md) 的 ISR 规则表 |

## 下一步

- 完整 API 参考：[api.md](api.md)
- 配置项与各后端内在限制：[config.md](config.md)
- CMake / 构建系统细节：[integration.md](integration.md)
- 为新内核/新框架写后端：[porting.md](porting.md)
