# X-HiBer-OS

STM32 嵌入式 C/C++ 支撑库：统一状态码、SPSC 无锁环形缓冲、侵入式链表，以及一层可切换后端的 RTOS 抽象（线程 / 计数信号量 / 互斥量 / 临界区 / 时间基准）。后端在编译期由 CMake 变量选定，业务代码一行不改即可在 CMSIS-RTOS V2、CMSIS-RTOS V1 语义、裸机（none）、LibXR 四种环境之间迁移。

**版本：0.1.0**（`XH_Base_Version()` 返回 `"0.1.0"`；CMake 工程 `VERSION 0.1.0`，并以 `XH_OS_VERSION_STRING_VALUE` 编译宏注入实现）。

## 定位

一个固件工程最常见的两类绑定点：

1. **业务代码直接调用内核 API**（`osThreadNew`、`xTaskCreate`、`HAL_GetTick`……）。一旦从"有 RTOS"换成"裸机轮询"、或从 CMSIS V1 工程换成 V2 工程，所有调用点都要重写。
2. **每个项目都重写一遍的基础件**：错误码各定义一套、ISR 与线程之间手写共享缓冲、容器各自 malloc。

本库把这两件事一次收敛：

- **一套固定接口**：C++ 权威接口 `XH::OS::v1::*`（`xh_os.hpp`）与 C 兼容层 `XH_OS_v1_*`（`xh_os.h`，仅是前者的浅封装转调）。接口层无虚函数、无异常、无 RTTI、自身零动态分配；句柄是不透明指针，四种后端间 ABI 一致。
- **链接期换后端**：`XH_OS_BACKEND` 选 `cmsis_v2` / `cmsis_v1` / `none` / `libxr`，业务与其余 X-HiBer 库只链接聚合目标 `xhiber_os`，不感知后端。
- **随库附赠基础件**：19 值统一状态码 `XH_Status`（`int32_t` 底座，数值语义与 LibXR ErrorCode 对齐）、单生产者/单消费者无锁字节环 `XH_Base_ByteRing`（零拷贝区间 + DMB 发布屏障）、零分配侵入式链表 `XH_Base_List`。

## 特性

- 统一状态码 `XH_Status`：正值 = 进行中，`0` = 成功，负值 = 失败原因；`XH_Base_StatusToString` 不分配内存，可在 ISR / 日志里安全使用。
- C++ 权威接口 `XH::OS::v1::{Time, Critical, Thread, Semaphore, Mutex, System}`，`Critical::Guard` 提供 RAII 临界区。
- C 兼容层 `XH_OS_v1_*` 与 C++ 接口语义完全一致；纯 C 编译单元可直接调用。
- 四后端链接期可换：CMSIS-RTOS V2、CMSIS-RTOS V1 语义（直连 FreeRTOS 内核 API）、裸机（none，非阻塞退化）、LibXR（可选依赖）。
- SPSC 无锁环形缓冲：容量 2 的幂、掩码回绕无除法、`WritePtr/CommitWrite` 与 `ReadPtr/Consume` 提供跨回绕点的连续区间零拷贝访问；C++ 侧另有定长字节环 `XH_Base_StaticByteRing<N>` 与定长元素环 `XH_Base_SpscRing<T, N>`。
- 侵入式双向链表（带哨兵、O(1) 增删、O(1) 长度），C++ 视图 `XH_Base_IntrusiveList<T>` 类型安全且零分配。
- 线程优先级 7 档（Idle=1 … Realtime=48，与 CMSIS 对齐），cmsis_v1 后端按 `configMAX_PRIORITIES` 线性映射，任何配置下相对顺序不变。
- 微秒级周期计数：`Time::Cycles()` / `XH_OS_v1_CycleCount`（Cortex-M3/M4/M7 为 DWT `CYCCNT`，内部幂等使能；无硬件计数器环境自动退化为微秒计数），配套 `Time::CyclesPerUs()` / `XH_OS_v1_CyclesPerUs` 换算系数；两者 ISR 安全、无锁，32 位回绕由调用方无符号差值处理（@168 MHz 约 25.6 s 回绕一次）。
- CMSIS_V2 后端支持把线程栈放进 CCM RAM（应用实现 `XH_OS_v1_AllocThreadStack` 钩子）。
- 双语言：C23 与 C++17（libxr 后端因 LibXR 需要 C++20，仅该后端自动抬升标准）。

## 目录结构

```
X-HiBer-OS/
├── Interface/
│   ├── include/            xh_def.h / xh_os.h / xh_os.hpp / xh_ring.h / xh_ring.hpp /
│   │                       xh_list.h / xh_list.hpp / xh_base.h / xh_base.hpp /
│   │                       xh_os_bsp.h（内部接口，外部勿包含）
│   └── src/                xh_base_common.c / xh_base_ring.c / xh_base_list.c / xh_os.cpp
├── BSP/src/
│   ├── cmsis_v2/           CMSIS-RTOS V2 后端（默认）
│   ├── cmsis_v1/           CMSIS-RTOS V1 语义后端（直连 FreeRTOS 内核 API）
│   ├── none/               裸机后端（静态池 + 非阻塞退化）
│   └── libxr/              LibXR 后端（可选依赖）
├── docs/                   quickstart / api / config / integration / porting
└── CMakeLists.txt
```

## 依赖与集成

### 外部依赖（按后端）

| 后端 | `XH_OS_BACKEND` | 依赖宿主工程提供 | 语言标准 |
|---|---|---|---|
| CMSIS-RTOS V2 | `cmsis_v2`（默认） | `cmsis_os2.h/c` 与 FreeRTOS | C23 / C++17 |
| CMSIS-RTOS V1 语义 | `cmsis_v1` | FreeRTOS 内核（`FreeRTOS.h` / `task.h` / `semphr.h`） | C23 / C++17 |
| 裸机 | `none` | 无任何依赖 | C23 / C++17 |
| LibXR | `libxr` | LibXR 源码树（含 `src/` 与 `system/<XH_LIBXR_SYSTEM>/`） | C23 / **C++20** |

LibXR 是**纯可选后端**：只有显式 `XH_OS_BACKEND=libxr` 时构建才涉及它，其余三个后端与其完全无关。

### submodule + CMake 引入

```cmake
# git submodule add <本仓库地址> submodules/X-HiBer-OS

set(XH_OS_BACKEND "cmsis_v2" CACHE STRING "" FORCE)
add_subdirectory(submodules/X-HiBer-OS)
target_link_libraries(app PRIVATE xhiber_os)
```

业务与其余库统一只链接聚合目标 `xhiber_os`（别名 `XH::os`），它会带上接口层与后端实现。

### CMake 缓存变量（全部）

| 变量 | 类型 | 默认值 | 取值 / 说明 |
|---|---|---|---|
| `XH_OS_BACKEND` | STRING | `cmsis_v2` | `none` / `cmsis_v1` / `cmsis_v2` / `libxr`，四选一 |
| `XH_OS_LIB_TYPE` | STRING | `STATIC` | `STATIC` / `OBJECT`（接口层与后端库的库类型；聚合库 `xhiber_os` 固定 STATIC） |
| `XH_LIBXR_DIR` | PATH | 空 | 仅 `libxr` 后端必填：LibXR 源码根目录，须含 `src/libxr.hpp` 与 `system/<XH_LIBXR_SYSTEM>`，否则配置期报错 |
| `XH_LIBXR_SYSTEM` | STRING | `freertos` | LibXR 系统适配层目录名：`freertos` / `linux` / `none` / `threadx` / `webasm` / `webots` |
| `XH_LIBXR_TARGET` | STRING | `xr` | LibXR 的 CMake 目标名，须在本库 `add_subdirectory` 之前已存在 |
| `XH_LIBXR_PLATFORM_INIT` | BOOL | `OFF` | `ON` 时 `XH_OS_v1_Init` 内部调用一次 `LibXR::PlatformInit()`（应用自行初始化更可控，默认关闭） |

详细集成步骤（含 libxr 后端的完整引入顺序）见 [docs/integration.md](docs/integration.md)。

## 快速上手

以 CMSIS-RTOS V2 工程为例。初始化顺序要求：`XH::OS::System::Init()` / `XH_OS_v1_Init()` 在 RTOS 调度器启动前调用（幂等，可重复调用）。

### C++（权威接口）

```cpp
#include "cmsis_os2.h"   /* 宿主工程原有 */
#include "xh_os.hpp"

static XH::OS::Semaphore s_ready;

static void Worker(void *arg) {
  (void)arg;
  for (;;) {
    if (s_ready.Wait(XH_OS_WAIT_FOREVER) == XH_STATUS_OK) {
      /* 处理本次事件 */
    }
  }
}

int main(void) {
  HAL_Init();                /* 宿主工程原有初始化 */
  SystemClock_Config();

  osKernelInitialize();      /* 宿主工程的内核启动流程 */
  XH::OS::System::Init();    /* 幂等；cfg 缺省为 nullptr */
  s_ready.Create(0u);        /* max=0 → 上限=initial+1，二值信号量习惯用法 */

  XH::OS::Thread worker;
  worker.Create("worker", Worker, nullptr,
                1024u, XH_OS_PRIO_NORMAL);   /* stack_size=0 时用后端默认栈 */

  osKernelStart();
  for (;;) { /* 不会到达 */ }
}
```

### C（兼容层）

```c
#include "cmsis_os2.h"   /* 宿主工程原有 */
#include "xh_os.h"

static XH_OS_Sem s_ready;

static void Worker(void *arg) {
  (void)arg;
  for (;;) {
    if (XH_OS_v1_SemWait(s_ready, XH_OS_WAIT_FOREVER) == XH_STATUS_OK) {
      /* 处理本次事件 */
    }
  }
}

int main(void) {
  XH_OS_ThreadCfg cfg = {"worker", 1024u, XH_OS_PRIO_NORMAL, false};
  XH_OS_Thread worker;

  osKernelInitialize();
  XH_OS_v1_Init(NULL);                       /* CMSIS 后端忽略 cfg */
  s_ready = XH_OS_v1_SemCreate(0u, 0u);
  XH_OS_v1_ThreadCreate(&cfg, Worker, NULL, &worker);
  osKernelStart();
  for (;;) { /* 不会到达 */ }
}
```

线程入口统一签名为 `void (*)(void *)`（`XH_OS_ThreadFn`），C / C++ 共用。

## 配置参考

### XH_OS_Config

```c
typedef struct XH_OS_Config {
  uint32_t (*tick_fn)(void);   /* 毫秒 tick 源，典型实现：HAL_GetTick */
} XH_OS_Config;
```

| 后端 | `tick_fn` 的作用 |
|---|---|
| `none` | **必需**（唯一时间基准）。为 `nullptr` 时 `XH_OS_v1_TickGet` 恒返回 0，`XH_OS_v1_Delay` 立即返回 |
| `libxr` | 优先采用；为 `nullptr` 时退回 `LibXR::Thread::GetTime()` |
| `cmsis_v1` / `cmsis_v2` | 忽略（内核自带毫秒基准） |

### 后端能力对照表

| 能力 | cmsis_v2 | cmsis_v1 | none | libxr |
|---|---|---|---|---|
| 线程创建 / 终止 | 支持 | 支持 | `XH_STATUS_NOT_SUPPORT` / `nullptr` | 支持（终止要求调度器已运行） |
| 当前线程句柄 | 支持 | 支持 | `nullptr` | 支持（指向库内静态存储，勿长期持有） |
| 信号量阻塞等待 | 支持（调度器未启动时退化为非阻塞查计数） | 支持 | 非阻塞：计数为 0 立即 `XH_STATUS_TIMEOUT` | 支持（调度器未启动时退化同左） |
| `SemPostFromISR` 的 `*woken` | 恒写 `false`（CMSIS 自理 PendSV） | 写入真实值并内部执行 `portYIELD_FROM_ISR` | 恒写 `false` | 恒写 `false`（LibXR 内部已切换） |
| 互斥量 | `osMutexNew`（内核带优先级继承） | `xSemaphoreCreateMutex`（内核带优先级继承） | 可嵌套中断屏蔽（`Lock` 恒成功，超时被忽略） | `LibXR::Mutex`；有限超时为 `TryLock` + 1 ms 轮询实现 |
| `stack_in_ccm` | 生效（需应用钩子，见下文"线程栈与 CCM"） | 忽略 | 无意义 | **不生效**（LibXR 固定动态创建） |
| 优先级语义 | 直接作为 `osPriority_t`（数值已对齐） | 1..48 线性映射到 0..`configMAX_PRIORITIES-1` | 忽略 | 映射到 LibXR 5 档（REALTIME/HIGH/MEDIUM/LOW/IDLE） |
| 周期计数 `CycleCount` / `CyclesPerUs` | DWT `CYCCNT` / `SystemCoreClock ÷ 1e6` | 同左 | `TickGet() × 1000` 微秒 / 1（无 `tick_fn` 时 0） | 有 CMSIS 设备头时同 CMSIS 后端，否则微秒退化 / 1（无 `tick_fn` 时 0） |
| 信号量计数上限 | `max`（`max=0` 时为 `initial+1`） | 同左（`max==1` 时用二值信号量实现） | `max`，最大 0x7FFFFFFF | 忽略 `max`，恒为无上限计数信号量（仅当 `max!=0` 且 `initial>max` 时创建失败） |

## 行为与约束

### ISR 使用规则

| 类别 | 函数 | ISR 内是否可用 |
|---|---|---|
| 专为 ISR | `XH_OS_v1_SemPostFromISR` / `XH::OS::Semaphore::PostFromISR` | 可（这是唯一正确的 ISR 投递路径，不要用 `SemPost`） |
| 只读查询 | `XH_OS_v1_TickGet`、`XH_OS_v1_CycleCount`、`XH_OS_v1_CyclesPerUs`、`XH_OS_v1_SemGetCount`、环形缓冲全部函数、链表全部函数、`XH_Base_StatusToString` / `XH_Base_Version` | 可 |
| 临界区 | `XH_OS_v1_CriticalEnter` / `XH_OS_v1_CriticalExit`（PRIMASK 保存/恢复，线程与 ISR 语义一致） | 可 |
| 阻塞 / 内核调度类 | `Delay`、`Yield`、`ThreadCreate`、`ThreadTerminate`、`ThreadSelf`、`SemWait`、`SemPost`（线程版）、`MutexCreate/Lock/Unlock/Delete`、`System::Init` | **禁止** |

### 无 RTOS 后端（none）的容量上限

none 后端用静态池实现信号量与互斥量，超出即创建失败（返回 `nullptr`）：

- 信号量：最多 **8** 个，单个计数上限 0x7FFFFFFF；
- 互斥量：最多 **4** 个，语义为可嵌套中断屏蔽（`depth` 计数，最外层解锁才恢复中断）；
- 线程一律不提供：`XH_OS_v1_ThreadCreate` 返回 `XH_STATUS_NOT_SUPPORT`，`XH_OS_v1_ThreadSelf` 返回 `nullptr`；
- 所有"等待"退化为非阻塞：`SemWait` 计数为 0 时立刻返回 `XH_STATUS_TIMEOUT`，`MutexLock` 恒成功；
- `Delay` 基于 `tick_fn` 忙等（会占满 CPU），无 `tick_fn` 时立即返回。

### 线程栈与 CCM

- `stack_size` 传 0 使用后端默认值：cmsis_v1 为 `configMINIMAL_STACK_SIZE * sizeof(StackType_t)`，libxr 为 1024 字节，cmsis_v2 交给 CMSIS 默认。
- `stack_in_ccm` **仅 cmsis_v2 后端生效**，且必须同时满足：`stack_size != 0`；应用实现弱符号钩子 `XH_OS_v1_AllocThreadStack(uint32_t size)` 并返回非空指针（返回 `nullptr` 则回退为 RTOS 自行分配）。返回的内存生命周期必须覆盖线程全程，由应用负责释放。
- CCM 路径只能经 C 兼容层 `XH_OS_v1_ThreadCreate` 使用（C++ `Thread::Create` 固定以 `stack_in_ccm = false` 走普通路径）。
- CMSIS-RTOS2 的静态创建要求同时提供控制块；库内为此使用一块 **256 字节共享静态存储**，因此同一时刻只应存在一个 `stack_in_ccm` 线程，创建下一个之前必须让前一个先结束。

### 临界区与时间

- 临界区内**禁止任何阻塞调用**；单次持有时长应保持在几十微秒以内，否则会推迟 SysTick 造成 tick 丢失。
- 调度器未启动时，cmsis_v1 / cmsis_v2 / libxr 后端的 `Delay` 静默返回（不阻塞、也不报错）；此阶段如需阻塞延时请使用宿主工程的 `HAL_Delay` 或轮询 `TickGet`。
- `XH_OS_WAIT_FOREVER`（0xFFFFFFFF）表示永久等待；none 后端一律按非阻塞处理。

## 性能与资源开销

以下数值在 STM32F407 @168 MHz、`-Os` 优化、DWT 周期计数（`XH_OS_v1_CycleCount`）、每项 512 轮取 min/avg 的条件下测得；链接期占用取自真实固件 Release 映像的逐库统计。

| 操作 | 最小 | 平均 | 折算 |
| --- | --- | --- | --- |
| `TickGet` | 47 周期 | 47 | ≈0.28 µs |
| `CycleCount` | 52 | 52 | ≈0.31 µs |
| `XH_IrqSave` + `XH_IrqRestore` 成对 | 30 | 30 | ≈0.18 µs |
| `ByteRing` 16 B 写+读 | 455 | 502 | ≈2.7 µs |
| `List` 插入+摘除 | 132 | 150 | ≈0.79 µs |

资源：FLASH 1331 B / SRAM 521 B（`-Os` 实测固件映像）。

## 版本

- 库版本 **0.1.0**：CMake `project(X-HiBer-OS VERSION 0.1.0)`，运行时 `XH_Base_Version()` 返回 `"0.1.0"`。
- 编译期常量：`XH_BASE_VERSION_MAJOR = 0`、`XH_BASE_VERSION_MINOR = 1`、`XH_BASE_VERSION_PATCH = 0`（`XH_Base_VersionConst`）。
- 接口层以 `XH_OS_VERSION_STRING_VALUE="0.1.0"` 编译宏注入版本字符串。

## 文档索引

- [docs/quickstart.md](docs/quickstart.md) —— 集成到首个工程的完整步骤
- [docs/api.md](docs/api.md) —— 全部 API 参考（状态码 / OS 抽象 / 环形缓冲 / 链表）
- [docs/config.md](docs/config.md) —— 配置详解（XH_OS_Config、缓存变量、编译宏、各后端内在限制）
- [docs/integration.md](docs/integration.md) —— CMake 集成与构建系统细节
- [docs/porting.md](docs/porting.md) —— 移植指南（新增 OS 后端）
