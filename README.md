# X-HiBer-OS

**通用嵌入式基础库**：状态码、无锁 SPSC 环形缓冲、侵入式链表、OS 抽象子系统。
与通讯无关，不依赖任何第三方库，可单独用于任意 C23 / C++17 嵌入式工程。

`X-HiBer-CAN` / `CANP` / `UART` / `CANStream` 只是它的使用者之一，不是它的前提。

## 接口分层

```
xh_os.hpp    XH::OS::v1::{System, Time, Critical, Thread, Semaphore, Mutex}   ← 权威接口
xh_os.h      XH_OS_v1_*                                                       ← C 兼容层，只转调
xh_os_bsp.h  XH_OS_BSP_*                                                      ← 后端原语（内部）
```

- **C++ 是默认接口**：`v1` 是 `inline namespace`，所以 `XH::OS::Thread` 与 `XH::OS::v1::Thread` 等价；
  将来加 `v2` 时把 `inline` 从 v1 移到 v2 即可切换默认版本，用户代码零改动。
- **C 兼容层**：C 没有命名空间，符号里带版本段（`XH_OS_v1_Init`），避免跨组件冲撞。
- 头文件命名：`.h` = C 接口，`.hpp` = C++ 默认接口。

## 特性

- **OS 后端可替换**：同一套接口，编译时选 `cmsis_v2` / `cmsis_v1` / `none` 之一，
  业务代码零改动（与 STM32 HAL 的多实现方式一致）。裸机工程用 `none` 同样可用。
- **软依赖 CCM**：线程栈可要求放进 CCM（`stack_in_ccm`），由 CCM 库提供 `XH_OS_v1_AllocThreadStack`；
  **没有 CCM 库或池已满时自动退回 RTOS 堆**，OS 照常工作。
- **无锁 SPSC 环形缓冲**：索引回绕用掩码，生产/消费各占一端；提供零拷贝连续区间指针，直接对接 DMA。
- **侵入式链表**：节点内嵌在业务对象里，增删 O(1)，零内存分配。
- **少宏、强类型**：状态码/优先级/风格都是带固定底层类型的枚举（C23 `enum E : int32_t`）。
- 无虚函数、无异常、无 RTTI、不做动态内存分配。

## OS 后端（可选依赖）

| `XH_OS_BACKEND` | 依赖 | 说明 |
| --- | --- | --- |
| `cmsis_v2`（默认） | 宿主工程的 CMSIS-RTOS V2 + FreeRTOS | 生产用 |
| `cmsis_v1` | 宿主工程的 CMSIS-RTOS V1 语义（本项目直接落原生 FreeRTOS） | 兼容老工程 |
| `none` | 无 | 裸机轮询 |
| `libxr` | **可选**：LibXR（XRobot 框架） | 线程/信号量/互斥量全走 `LibXR::Thread` / `Semaphore` / `Mutex` |

**LibXR 是可选依赖**：不选这个后端时，构建过程完全不涉及 LibXR，其余五个库也不会依赖它。
启用它需要显式传入 LibXR 的位置，并且 **LibXR 必须在 X-HiBer-OS 之前 `add_subdirectory`**：

```cmake
set(LIBXR_SYSTEM "freertos" CACHE STRING "" FORCE)   # 与目标平台一致
set(LIBXR_DRIVER "st" CACHE STRING "" FORCE)
set(LIBXR_NO_EIGEN ON CACHE BOOL "" FORCE)
add_subdirectory(<path>/libxr libxr)
target_link_libraries(xr PUBLIC stm32cubemx)          # LibXR 的 ST 驱动需要 main.h/FreeRTOS.h

set(XH_OS_BACKEND "libxr" CACHE STRING "" FORCE)
set(XH_LIBXR_DIR "<path>/libxr" CACHE PATH "" FORCE)
add_subdirectory(submodules/X-HiBer-OS)
```

缺少 `XH_LIBXR_DIR` 或 LibXR 目标不存在时，配置阶段会给出明确报错，不会留下难懂的编译错误。

`libxr` 后端与 CMSIS 后端的已知差异：

- `stack_in_ccm` **不生效**（LibXR 的 `Thread::Create` 固定用 `xTaskCreate` 动态创建）；
- 计数信号量上限恒为 `UINT32_MAX`（LibXR 的语义）；
- 有限超时的互斥加锁用 `TryLock` + 1 ms 让出 CPU 轮询实现（LibXR 的 `Lock()` 没有超时参数）；
- 需要 `configTICK_RATE_HZ == 1000`（LibXR 的要求）。

实测（RM C 板B）：`os_style=3`，CAN / CANP / CANStream 全部正常运行，`pkt=150/150`、
`cs=0/150/1800`、`csdrop=0`、`crdrop=0`。

## 快速开始

```cmake
set(XH_OS_BACKEND "cmsis_v2" CACHE STRING "" FORCE)   # none | cmsis_v1 | cmsis_v2
set(XH_OS_LIB_TYPE "STATIC" CACHE STRING "" FORCE)    # STATIC | OBJECT
add_subdirectory(submodules/X-HiBer-OS)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE xhiber_os)
```

目标一览：

| 目标 | 内容 |
| --- | --- |
| `xhiber_os_interface` | 状态码 / 环形缓冲 / 链表 / 接口声明，与 OS 无关 |
| `xhiber_os_bsp` | 按 `XH_OS_BACKEND` 选后端实现 |
| `xhiber_os` | **聚合入口**（固定 STATIC），业务与其余库只链接它 |

### C++（默认）

```cpp
#include "xh_os.hpp"

XH::OS::System::Init(nullptr);            // RTOS 启动前

XH::OS::Thread th;
th.Create("worker", Worker, nullptr, 2048u, XH_OS_PRIO_NORMAL);

XH::OS::Semaphore sem;
sem.Create(0u, 1u);
sem.Wait(XH_OS_WAIT_FOREVER);

{
  XH::OS::Critical::Guard g;              // RAII 临界区（仅任务上下文）
  /* 临界区代码 */
}

uint32_t now = XH::OS::Time::Millis();
```

### C 兼容层

```c
#include "xh_os.h"

XH_OS_v1_Init(NULL);
uint32_t now = XH_OS_v1_TickGet();
```

## 已验证

| 项 | 结果 |
| --- | --- |
| `cmsis_v2` 后端 | `os_style=2`，线程/信号量自检 `failures=0` |
| `cmsis_v1` 后端 | `os_style=1`，CAN/CANP/CANStream 全部正常 |
| `none` 后端 | 编译通过（裸机轮询语义） |
| C++ 权威接口 | 板上自检 `CPPAPI=0xfd`（7 项全过） |
| CCM 线程栈 | 栈地址 `0x10000d48`（在 CCM 内）；CCM 池满时自动降级到 RTOS 堆 |
| 库型 | STATIC 与 OBJECT 两种均编译链接通过 |

## 注意

- `XH_OS_CriticalEnter/Exit` 落到 `taskENTER_CRITICAL` 语义，**只能在任务上下文调用**，
  不要在中断里用（会让系统整体失步）。
- 提供 `stack_mem` 给 `osThreadNew` 时必须同时提供 `cb_mem`/`cb_size`，否则 CMSIS-RTOS2
  会直接返回 NULL（本库已处理）。

## 文档

| 文档 | 内容 |
| --- | --- |
| [docs/quickstart.md](docs/quickstart.md) | 最小可用示例 |
| [docs/api.md](docs/api.md) | 状态码、环形缓冲、链表、OS 接口 |
| [docs/config.md](docs/config.md) | CMake 选项、内存与栈配置 |
| [docs/integration.md](docs/integration.md) | 以 submodule 集成、库型选择 |
| [docs/porting.md](docs/porting.md) | 移植到新 OS / 新芯片 |

## 许可

LGPL-3.0，见 [LICENSE](LICENSE)。
