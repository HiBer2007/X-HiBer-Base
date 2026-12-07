# 快速开始

## 1. 引入

```bash
git submodule add https://github.com/HiBer2007/X-HiBer-OS.git submodules/X-HiBer-OS
```

```cmake
set(XH_OS_BACKEND "cmsis_v2" CACHE STRING "" FORCE)  # 见下表
add_subdirectory(submodules/X-HiBer-OS)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE xhiber_os)
```

`XH_OS_BACKEND` 取值：

| 值 | 适用工程 | 依赖 |
| --- | --- | --- |
| `cmsis_v2`（默认） | CubeMX 选了 CMSIS-RTOS V2（FreeRTOS 内核） | `cmsis_os2.c` + FreeRTOS |
| `cmsis_v1` | CMSIS-RTOS V1 工程，或只有 FreeRTOS 内核 | FreeRTOS 内核（`task.c`/`queue.c`/`semphrs`） |
| `none` | 裸机，无 RTOS | 无（时间基准由回调提供） |
| `libxr` | 工程已使用 LibXR（XRobot 框架） | **可选**：LibXR 源码，其余后端不涉及它 |

头文件目录会被自动加入；C 侧 `#include "xh_base.h"`，C++ 侧 `#include "xh_base.hpp"`。

> **接口命名**：C++ 是权威接口（`XH::OS::v1::*`，`v1` 是 inline namespace）；
> `.h` 里的 C 函数都带版本段，形如 `XH_OS_v1_Init`。`.hpp` 是 C++ 默认接口。

### 可选后端：LibXR

LibXR **不是必需依赖**：不选 `libxr` 时，配置、编译、链接全程不涉及它。

```cmake
# 1) LibXR 必须在 X-HiBer-OS 之前引入
set(LIBXR_SYSTEM "freertos" CACHE STRING "" FORCE)   # 按目标平台的系统层
set(LIBXR_DRIVER "st"       CACHE STRING "" FORCE)
set(LIBXR_NO_EIGEN ON       CACHE BOOL   "" FORCE)
add_subdirectory(<path>/libxr libxr)
target_link_libraries(xr PUBLIC stm32cubemx)   # LibXR 的 ST 驱动需要 main.h / FreeRTOS.h

# 2) 再选后端
set(XH_OS_BACKEND "libxr" CACHE STRING "" FORCE)
set(XH_LIBXR_DIR "<path>/libxr" CACHE PATH "" FORCE)
add_subdirectory(submodules/X-HiBer-OS)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE xhiber_os)
```

缺少 `XH_LIBXR_DIR`、目录不对、或 LibXR 目标不存在时，**配置阶段**就会给出可操作的报错，
不会留下难懂的编译错误。

选择 `libxr` 后，线程/信号量/互斥量全部落到 `LibXR::Thread` / `LibXR::Semaphore` / `LibXR::Mutex`。
与 CMSIS 后端的已知差异：

| 项 | 说明 |
| --- | --- |
| `stack_in_ccm` | **不生效**（LibXR 的 `Thread::Create` 固定用 `xTaskCreate` 动态创建） |
| 计数信号量上限 | 恒为 `UINT32_MAX`（LibXR 语义） |
| 有限超时的互斥加锁 | 用 `TryLock` + 1 ms 让出 CPU 轮询实现（`Lock()` 没有超时参数） |
| tick 频率 | 要求 `configTICK_RATE_HZ == 1000` |
| 时间基准 | 优先用 `XH_OS_Config::tick_fn`（如 `HAL_GetTick`），**不依赖 LibXR Timebase** |

## 2. 有 RTOS（CMSIS-RTOS V2）

```c
#include "cmsis_os.h"
#include "xh_base.h"

static XH_OS_Sem s_rx_sem;

void App_Init(void)
{
  /* 在 osKernelStart() 之前完成，不碰调度器 */
  XH_OS_v1_Init(nullptr);
  s_rx_sem = XH_OS_v1_SemCreate(0, 1);

  XH_OS_ThreadCfg cfg = {
      .name = "app_rx",
      .stack_size = 512,
      .priority = XH_OS_PRIO_ABOVE_NORMAL,
      .stack_in_ccm = false,
  };
  XH_OS_v1_ThreadCreate(&cfg, App_RxThread, nullptr, nullptr);
}

void App_RxThread(void *arg)
{
  for (;;) {
    if (XH_OS_v1_SemWait(s_rx_sem, XH_OS_WAIT_FOREVER) == XH_STATUS_OK) {
      /* 处理数据 */
    }
  }
}

/* ISR 里唤醒线程 */
void App_OnData(void)
{
  bool woken = false;
  XH_OS_v1_SemPostFromISR(s_rx_sem, &woken);
  /* CMSIS 后端不需要手动 context switch；woken 仅作提示 */
}
```

### 同一份逻辑的 C++ 写法（权威接口）

```cpp
#include "xh_os.hpp"

XH::OS::Thread  rx_thread;
XH::OS::Semaphore rx_sem;

void App_Init()
{
  XH::OS::System::Init(nullptr);      // 等价于 XH_OS_v1_Init

  rx_sem.Create(0u, 1u);              // 等价于 XH_OS_v1_SemCreate
  rx_thread.Create("app_rx", App_RxThread, nullptr, 512u, XH_OS_PRIO_ABOVE_NORMAL);

  if (XH::OS::System::Style() == XH_OS_STYLE_LIBXR) {
    /* 正在用 LibXR 后端（cmsis_v2 = 2 / cmsis_v1 = 1 / none = 0） */
  }
}
```

C 与 C++ 两种写法在四个后端上行为一致，**换后端不需要改业务代码**。

## 3. 无 RTOS（裸机）

```c
static uint32_t s_tick;

void App_Init(void)
{
  XH_OS_Config cfg = { .tick_fn = HAL_GetTick };
  XH_OS_v1_Init(&cfg);
}

void App_MainLoop(void)
{
  for (;;) {
    /* 没有线程：自己按需要的时序轮询 */
    XH_OS_v1_Delay(1);
  }
}
```

裸机下：

- `XH_OS_v1_ThreadCreate` 返回 `XH_STATUS_NOT_SUPPORT`，不要调用；
- 所有 `XH_OS_v1_SemWait` 都是非阻塞的：返回 `XH_STATUS_TIMEOUT` 表示当前没有数据；
- `XH_OS_v1_Delay` 基于 `tick_fn` 忙等。

## 4. 环形缓冲（ISR 收 / 线程取）

```c
static uint8_t s_rx_mem[256];
static XH_Base_ByteRing s_rx;

void App_Init(void) { XH_Base_ByteRingInit(&s_rx, s_rx_mem, sizeof(s_rx_mem)); }

/* ISR */
void App_RxIsr(const uint8_t *data, uint32_t len)
{
  (void)XH_Base_ByteRingWrite(&s_rx, data, len);  /* 满了截断，返回值即实际写入 */
}

/* 线程 */
void App_RxThread(void *arg)
{
  uint8_t buf[64];
  for (;;) {
    uint32_t n = XH_Base_ByteRingRead(&s_rx, buf, sizeof(buf));
    if (n != 0u) {
      /* 处理 buf[0..n) */
      continue;
    }
    XH_OS_v1_Delay(1);
  }
}
```

容量会自动向下取整到 2 的幂（256 → 256，200 → 128）。

## 5. 零拷贝区间（对接 DMA）

```c
uint32_t contig = 0;
uint8_t *dst = XH_Base_ByteRingWritePtr(&s_rx, &contig);  /* 连续可写区间 */
if (dst != nullptr) {
  memcpy(dst, src, n);
  XH_Base_ByteRingCommitWrite(&s_rx, n);                   /* 提交后才对读者可见 */
}
```

## 6. 下一步

- 接入 CCM 高速内存：见 `X-HiBer-CCM` 的 `docs/quickstart.md`
- 完整接口：见 [api.md](api.md)
