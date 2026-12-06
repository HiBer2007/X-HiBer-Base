# 快速开始

## 1. 引入

```bash
git submodule add https://github.com/HiBer2007/X-HiBer-Base.git submodules/X-HiBer-Base
```

```cmake
set(XH_BASE_OS "cmsis_v2" CACHE STRING "" FORCE)  # 见下表
add_subdirectory(submodules/X-HiBer-Base)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE xhiber_base_all)
```

`XH_BASE_OS` 取值：

| 值 | 适用工程 | 依赖 |
| --- | --- | --- |
| `cmsis_v2` | CubeMX 选了 CMSIS-RTOS V2（FreeRTOS 内核） | `cmsis_os2.c` + FreeRTOS |
| `cmsis_v1` | CMSIS-RTOS V1 工程，或只有 FreeRTOS 内核 | FreeRTOS 内核（`task.c`/`queue.c`/`semphrs`） |
| `none` | 裸机，无 RTOS | 无（时间基准由回调提供） |

头文件目录会被自动加入；C 侧 `#include "xh_base.h"`，C++ 侧 `#include "xh_base.hpp"`。

## 2. 有 RTOS（CMSIS-RTOS V2）

```c
#include "cmsis_os.h"
#include "xh_base.h"

static XH_OS_Sem s_rx_sem;

void App_Init(void)
{
  /* 在 osKernelStart() 之前完成，不碰调度器 */
  XH_OS_Init(nullptr);
  s_rx_sem = XH_OS_SemCreate(0, 1);

  XH_OS_ThreadCfg cfg = {
      .name = "app_rx",
      .stack_size = 512,
      .priority = XH_OS_PRIO_ABOVE_NORMAL,
      .stack_in_ccm = false,
  };
  XH_OS_ThreadCreate(&cfg, App_RxThread, nullptr, nullptr);
}

void App_RxThread(void *arg)
{
  for (;;) {
    if (XH_OS_SemWait(s_rx_sem, XH_OS_WAIT_FOREVER) == XH_STATUS_OK) {
      /* 处理数据 */
    }
  }
}

/* ISR 里唤醒线程 */
void App_OnData(void)
{
  bool woken = false;
  XH_OS_SemPostFromISR(s_rx_sem, &woken);
  /* CMSIS 后端不需要手动 context switch；woken 仅作提示 */
}
```

## 3. 无 RTOS（裸机）

```c
static uint32_t s_tick;

void App_Init(void)
{
  XH_OS_Config cfg = { .tick_fn = HAL_GetTick };
  XH_OS_Init(&cfg);
}

void App_MainLoop(void)
{
  for (;;) {
    /* 没有线程：自己按需要的时序轮询 */
    XH_OS_Delay(1);
  }
}
```

裸机下：

- `XH_OS_ThreadCreate` 返回 `XH_STATUS_NOT_SUPPORT`，不要调用；
- 所有 `XH_OS_SemWait` 都是非阻塞的：返回 `XH_STATUS_TIMEOUT` 表示当前没有数据；
- `XH_OS_Delay` 基于 `tick_fn` 忙等。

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
    XH_OS_Delay(1);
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
