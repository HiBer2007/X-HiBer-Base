# 配置参考

本库的配置面分四层：运行时配置结构（`XH_OS_Config` / `XH_OS_ThreadCfg`）、CMake 缓存变量、编译宏、以及各后端的内在限制（容量上限、必须满足的宿主内核配置）。所有内容以源码为准。

## 1. 运行时配置：XH_OS_Config

```c
typedef struct XH_OS_Config {
  uint32_t (*tick_fn)(void);   /* 毫秒 tick 源，典型实现：HAL_GetTick */
} XH_OS_Config;
```

唯一字段 `tick_fn`，经 `XH_OS_v1_Init(&cfg)` / `XH::OS::System::Init(&cfg)` 传入；传 `nullptr` 结构指针等价于 `tick_fn = nullptr`。

| 后端 | `tick_fn` 语义 |
|---|---|
| `none` | **必须提供**，是唯一时间基准。缺省时 `XH_OS_v1_TickGet` 恒返回 0；`XH_OS_v1_Delay` 立即返回；`XH_OS_v1_CyclesPerUs` 返回 0（无时间基准，调用方判 0）；`XH_OS_v1_SemWait` 仍可工作（非阻塞） |
| `libxr` | 优先采用；缺省时退回 `LibXR::Thread::GetTime()`（LibXR Timebase） |
| `cmsis_v1` / `cmsis_v2` | 完全忽略，时间基准来自内核 |

`Init` 幂等，可重复调用；应在调度器启动前完成。

## 2. 运行时配置：XH_OS_ThreadCfg

```c
typedef struct XH_OS_ThreadCfg {
  const char *name;      /* 调试用名字，可为 nullptr */
  uint32_t stack_size;   /* 栈字节数；0 表示使用后端默认值 */
  XH_OS_Priority priority;
  bool stack_in_ccm;     /* 仅 cmsis_v2 且应用提供 XH_OS_v1_AllocThreadStack 时生效 */
} XH_OS_ThreadCfg;
```

| 字段 | 取值规则 |
|---|---|
| `name` | `nullptr` 合法（libxr 后端缺省用 `"xh_os"`） |
| `stack_size` | 0 → 后端默认：cmsis_v1 为 `configMINIMAL_STACK_SIZE * sizeof(StackType_t)`，libxr 为 1024 字节，cmsis_v2 交给 CMSIS；非 0 单位为**字节**（cmsis_v1 内部换算为字并向上取整） |
| `priority` | 见下表；cmsis_v2 直接作为 `osPriority_t`，cmsis_v1 线性映射，none 忽略，libxr 映射 5 档 |
| `stack_in_ccm` | 只在 cmsis_v2 后端且 `stack_size != 0` 且应用钩子返回非空时生效；**只能经 C 兼容层 `XH_OS_v1_ThreadCreate` 传入**（C++ `Thread::Create` 固定置 false） |

`XH_OS_Priority`（与 CMSIS 数值对齐，Idle=1 … Realtime=48）：

| 枚举 | 数值 | 枚举 | 数值 |
|---|---|---|---|
| `XH_OS_PRIO_IDLE` | 1 | `XH_OS_PRIO_ABOVE_NORMAL` | 32 |
| `XH_OS_PRIO_LOW` | 8 | `XH_OS_PRIO_HIGH` | 40 |
| `XH_OS_PRIO_BELOW_NORMAL` | 16 | `XH_OS_PRIO_REALTIME` | 48 |
| `XH_OS_PRIO_NORMAL` | 24 | | |

cmsis_v1 的映射公式：先把数值截到 [1, 48]，再 `(value - 1) * (configMAX_PRIORITIES - 1) / 47`，得到 0 .. `configMAX_PRIORITIES-1`。任何 `configMAX_PRIORITIES` 下"低于/等于/高于"的相对顺序都成立，但相邻两档可能落到同一 FreeRTOS 优先级（`configMAX_PRIORITIES` 很小时）。

libxr 的映射（5 档）：`>= REALTIME → REALTIME`；`>= ABOVE_NORMAL → HIGH`；`>= NORMAL → MEDIUM`；`> IDLE → LOW`；其余 `→ IDLE`。

## 3. CMake 缓存变量

| 变量 | 类型 | 默认 | 取值 | 作用 |
|---|---|---|---|---|
| `XH_OS_BACKEND` | STRING | `cmsis_v2` | `none` / `cmsis_v1` / `cmsis_v2` / `libxr` | 选择后端实现源文件；非法值配置期 `FATAL_ERROR` |
| `XH_OS_LIB_TYPE` | STRING | `STATIC` | `STATIC` / `OBJECT` | 接口层 `xhiber_os_interface` 与后端 `xhiber_os_bsp` 的库类型；聚合库 `xhiber_os` 固定 STATIC，不受此值影响 |
| `XH_LIBXR_DIR` | PATH | 空 | LibXR 源码根目录 | 仅 `libxr` 后端必填；配置期校验目录含 `src/libxr.hpp` 且存在 `system/<XH_LIBXR_SYSTEM>` |
| `XH_LIBXR_SYSTEM` | STRING | `freertos` | `freertos` / `linux` / `none` / `threadx` / `webasm` / `webots` | LibXR 的系统适配层目录名（`system/<name>`） |
| `XH_LIBXR_TARGET` | STRING | `xr` | 宿主工程中 LibXR 的目标名 | 后端以 `PUBLIC` 链接该目标；目标必须在 `add_subdirectory(X-HiBer-OS)` 之前已定义 |
| `XH_LIBXR_PLATFORM_INIT` | BOOL | `OFF` | `ON` / `OFF` | `ON` 时为后端定义 `XH_OS_LIBXR_CALL_PLATFORM_INIT=1`，`XH_OS_v1_Init` 内部调用一次 `LibXR::PlatformInit()`（建立 LibXR 定时器任务）；应用自行初始化更可控，默认 OFF |

非缓存的行为开关（在库 CMakeLists 内固定，宿主无需设置）：C 标准 23、C++ 标准 17（`*_STANDARD_REQUIRED` 均为 ON）；`POSITION_INDEPENDENT_CODE OFF`；GCC/Clang 下三个目标均加 `-Wall -Wextra`。libxr 后端例外地把 `xhiber_os_bsp` 的 C++ 标准抬到 **20**。

## 4. 编译宏

| 宏 | 默认 | 说明 |
|---|---|---|
| `XH_ASSERT_ENABLE` | 定义 `DEBUG` 或 `XH_DEBUG` 时为 1，否则 0 | `XH_ASSERT` 仅在 1 时生效；发布版零开销 |
| `XH_REQUIRE_ENABLE` | 1 | `XH_REQUIRE` 默认始终有效；置 0 可在极端性能场景关闭契约检查 |
| `XH_OS_VERSION_STRING_VALUE` | 由 CMake 注入 `"0.1.0"` | 版本字符串实现细节；直接包含头文件且不经 CMake 构建时退回内置 `"0.1.0"` |
| `XH_OS_LIBXR_CALL_PLATFORM_INIT` | 未定义 | 由 `XH_LIBXR_PLATFORM_INIT=ON` 触发（后端目标 `PRIVATE` 定义），应用无需手工设置 |

断言失败统一落到弱符号 `XH_Base_AssertFailed(file, line, expr)`；默认实现在 ARM 上执行 `cpsid i` 后死循环。覆盖方式：在应用任意翻译单元提供同名强符号（例如串口打印后复位）。

## 5. none 后端的容量上限

none 后端以静态池实现，`Init` 时清零全部槽位；超出容量时 `SemCreate` / `MutexCreate` 返回 `nullptr`：

| 资源 | 上限 | 常量 |
|---|---|---|
| 信号量 | 8 个 | `XH_OS_NONE_MAX_SEMS` |
| 互斥量 | 4 个 | `XH_OS_NONE_MAX_MUTEXES` |
| 单个信号量计数 | 0x7FFFFFFF | `XH_OS_NONE_MAX_SEM_COUNT` |

其余退化语义：线程一律 `XH_STATUS_NOT_SUPPORT`；`ThreadSelf` 返回 `nullptr`；`SemWait` 计数为 0 立即 `XH_STATUS_TIMEOUT`（超时参数被忽略）；`MutexLock` 恒成功且可嵌套（最外层才恢复中断），`MutexUnlock` 在未持有时返回 `XH_STATUS_STATE_ERR`；`Yield` 为编译器屏障空操作；`Delay` 基于 `tick_fn` 忙等占满 CPU；周期计数为微秒退化：`CycleCount = TickGet() * 1000`、`CyclesPerUs = 1`。

## 6. RTOS 后端对宿主内核配置的要求

| 后端 | 必须满足 |
|---|---|
| `cmsis_v2` | 提供 `cmsis_os2.h` 与 `cmsis_os2.c`（链接 FreeRTOS）；`osThreadNew` 等由 CubeMX 工程常规提供 |
| `cmsis_v1` | 提供 `FreeRTOS.h` / `task.h` / `semphr.h` 并链接 FreeRTOS 内核；后端**不依赖** `cmsis_os.c`（CMSIS V2 工程里它没有实现，因此直连内核 API）；`configMAX_PRIORITIES` 决定优先级映射结果 |
| `libxr` | LibXR 要求 `configTICK_RATE_HZ == 1000`；LibXR 与宿主 HAL 使用同一套 FreeRTOS；`xTaskGetSchedulerState` 等内核查询 API 可用（LibXR 的 freertos 适配层本就依赖它们，不引入新依赖）；C++20 |

周期计数的实现依赖：`cmsis_v1` / `cmsis_v2` 在 Cortex-M3/M4/M7（含 ARMv8-M Mainline）上走 DWT `CYCCNT`——需要 CMSIS 设备头可见，CubeMX 工程惯例由 `FreeRTOSConfig.h` 的 `CMSIS_device_header` 宏提供，其他工程可用同名编译宏指定；取不到该宏时按 ARMv7-M 架构固定地址直访（`SystemCoreClock` 用 CMSIS 标准声明解析）。`libxr` 后端仅在该宏可见时走 DWT（与 CMSIS 后端一致），否则退化为 `tick_fn` 的微秒计数（刻意不使用 LibXR Timebase）。Cortex-M0/M0+ 与非 ARM 目标一律自动退化为微秒计数，无需任何配置。

## 7. 临界区时序约束

`XH_OS_v1_CriticalEnter` / `Exit` 在四个后端统一实现为 PRIMASK 保存/屏蔽与恢复（线程与 ISR 语义一致）。使用规则：

- 临界区内**禁止任何阻塞调用**（`Delay`、`SemWait`、`MutexLock`、内核 API）。
- 单次持有时长保持在**几十微秒以内**：PRIMASK 屏蔽会推迟 SysTick，过长将造成系统 tick 丢失，内核时基随之失真。
- `Enter` 返回的令牌必须原样传回 `Exit`，不要手工构造或跨层传递。

## 8. 线程栈与 CCM 配置规则

- 默认路径（`stack_in_ccm = false` 或 `stack_size = 0`）：栈由 RTOS 从其堆中分配。
- CCM 路径（仅 cmsis_v2）：需同时满足 `stack_size != 0`、`stack_in_ccm = true`、应用实现弱符号钩子 `XH_OS_v1_AllocThreadStack(uint32_t size)` 且返回非空。钩子返回 `nullptr` 时静默回退为 RTOS 分配。
- 钩子内存的生命周期必须覆盖线程全程，释放由应用负责。
- CMSIS-RTOS2 的静态线程创建要求同时提供控制块（`cb_mem`/`cb_size`）；库内为此固定使用一块 256 字节共享静态存储。**同一时刻只应存在一个 `stack_in_ccm` 线程**：在第一个 CCM 线程仍存活时创建第二个，会复用同一块控制块存储导致损坏。需要多个 CCM 栈线程时，先终止前一个再创建下一个，或由应用侧自行扩展实现。

## 9. 相关文档

- 全部 API 与后端差异速查：[api.md](api.md)
- CMake 目标结构与集成步骤：[integration.md](integration.md)
- 入门步骤：[quickstart.md](quickstart.md)
