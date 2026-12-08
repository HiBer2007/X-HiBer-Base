# 移植指南

为一个新内核 / 新 RTOS 框架（以下称"目标 OS"）实现 X-HiBer-OS 后端的完整步骤。后端 = 实现一份内部原语接口 `xh_os_bsp.h`（共 23 个 `XH_OS_BSP_*` 函数）+ 在 `CMakeLists.txt` 注册一个分支。业务代码与其余 X-HiBer 库不感知任何后端细节。

`xh_os_bsp.h` 是**内部接口**：除本库后端实现外，任何代码不应包含它。公开 API（`XH::OS::v1::*` 与 `XH_OS_v1_*`）永远不经条件编译感知后端，切换后端等于换一个链接目标。

## 1. 何时需要移植

- 目标 OS 不属于现有四种（`cmsis_v2` / `cmsis_v1` / `none` / `libxr`）；
- 或同一内核需要不同的创建策略（例如全静态创建、MPU 受限栈）。

不需要移植的情形：只是换芯片（同后端可复用）；只是调整线程参数（`XH_OS_ThreadCfg` 已覆盖）；给线程栈换内存区（实现 `XH_OS_v1_AllocThreadStack` 钩子即可，无需新后端）。

## 2. 后端原语清单（必须全部实现）

新建 `BSP/src/<name>/xh_os_<name>.c`（或 `.cpp`，若目标 OS 是 C++ API），包含 `xh_os.h` 与 `xh_os_bsp.h`，实现以下 23 个函数。任何一个缺失都会在链接期报未定义符号。

| 分组 | 函数 |
|---|---|
| 风格 | `XH_OS_BSP_GetStyle` |
| 初始化 | `XH_OS_BSP_Init(cfg)`、`XH_OS_BSP_IsRunning` |
| 时间 | `XH_OS_BSP_TickGet`、`XH_OS_BSP_Delay(ms)`、`XH_OS_BSP_Yield`、`XH_OS_BSP_CycleCount`、`XH_OS_BSP_CyclesPerUs` |
| 临界区 | `XH_OS_BSP_CriticalEnter`、`XH_OS_BSP_CriticalExit(token)` |
| 线程 | `XH_OS_BSP_ThreadCreate(cfg, fn, arg, out)`、`XH_OS_BSP_ThreadTerminate(thread)`、`XH_OS_BSP_ThreadSelf` |
| 信号量 | `XH_OS_BSP_SemCreate(initial, max)`、`XH_OS_BSP_SemWait(sem, timeout_ms)`、`XH_OS_BSP_SemPost(sem)`、`XH_OS_BSP_SemPostFromISR(sem, woken)`、`XH_OS_BSP_SemGetCount(sem)`、`XH_OS_BSP_SemDelete(sem)` |
| 互斥量 | `XH_OS_BSP_MutexCreate`、`XH_OS_BSP_MutexLock(mutex, timeout_ms)`、`XH_OS_BSP_MutexUnlock(mutex)`、`XH_OS_BSP_MutexDelete(mutex)` |

## 3. 原语语义契约

以下每条都是公开 API 对使用者的承诺，后端必须兑现。

### 3.1 风格与初始化

- `GetStyle` 返回 `XH_OS_Style`。现有四值：`XH_OS_STYLE_NONE = 0`、`XH_OS_STYLE_CMSIS_V1 = 1`、`XH_OS_STYLE_CMSIS_V2 = 2`、`XH_OS_STYLE_LIBXR = 3`；新内核在 `xh_os.h` 的枚举里追加一个值（顺序追加，不改已有数值），供 `XH_OS_v1_GetStyle()` 查询。
- `Init(cfg)`：`cfg->tick_fn` 的消费策略必须写入文档（忽略 / 采用 / 优先采用）。`Init` 幂等：重复调用不得泄漏资源或重复登记。返回 `XH_STATUS_OK`；无失败路径时也允许返回其他负值。
- `IsRunning`：调度器已启动返回 true；裸机型后端恒 false。

### 3.2 时间

- `TickGet`：毫秒计数，32 位环绕。无时基可用时返回 0（none 后端的缺省行为）。
- `Delay(ms)`：`ms == 0` 直接返回；调度器未运行时**静默返回**（不得断言、不得空转占死 CPU——除非是裸机忙等型后端且提供了 tick 源）。
- `Yield`：无调度可让时为空操作。
- `CycleCount`：空闲递增的周期计数，32 位环绕（回绕由调用方用无符号差值处理，@168 MHz 约 25.6 s 回绕一次）。契约：
  - 目标有硬件周期计数器（如 Cortex-M3/M4/M7 的 DWT `CYCCNT`）时返回 CPU 周期，且**使能动作（`DEMCR.TRCENA` / `DWT.CYCCNTENA`）必须在函数内部幂等完成**——置一次静态标志，重复调用不得重复使能或清零计数器；调用方不承担任何初始化责任；
  - 没有硬件计数器时退化为微秒计数（`TickGet() * 1000` 一类实现），此时 `CyclesPerUs` 必须返回 1（计数单位已是微秒）；
  - `CyclesPerUs`：真周期计数时 = `SystemCoreClock / 1e6`，`SystemCoreClock` 为 0（时钟尚未初始化）时返回 1，首次读到有效时钟后把系数固定（只修正一次）；
  - 两个函数都必须 **ISR 安全**：只读寄存器 / 只读 tick，无锁、无阻塞；
  - 完全无时间基准时 `CyclesPerUs` 返回 **0**（调用方判 0 后不得再使用差值），绝不能在无时基时返回看似有效的计数。

### 3.3 临界区

- 两个后端统一走接口层 `XH_IrqSave` / `XH_IrqRestore`（PRIMASK），线程与 ISR 语义一致。除非目标 OS 提供更合适的原语（如 SMP 安全入口），直接转调即可。
- 不引入额外状态：令牌必须一次 `Enter` 对一次 `Exit`。

### 3.4 线程

- `ThreadCreate`：`fn == nullptr` 返回 `XH_STATUS_ARG_ERR`；`out` 可为 `nullptr`（仍需创建，只是不回写句柄）。`cfg == nullptr` 等价于 `{nullptr, 0, XH_OS_PRIO_NORMAL, false}`。
- `stack_size == 0` 用后端默认值并写入文档；非 0 按**字节**解释（内部换算成目标 OS 要求的单位）。
- `stack_in_ccm`：仅当你准备支持"应用供给栈"时才实现，且必须经钩子 `XH_OS_v1_AllocThreadStack(size)` 取内存（弱符号，默认返回 `nullptr` = 回退 RTOS 分配）；不打算支持就忽略该字段并在文档写明"不生效"（libxr 后端即如此）。
- 创建失败返回 `XH_STATUS_NO_MEM`（或更准确的负值），不抛异常、不分配后不回滚之外的隐式动作。
- `ThreadTerminate`：可终止自身且之后不返回（cmsis_v1 的 `vTaskDelete(nullptr)` 模式）；不支持终止时返回 `XH_STATUS_NOT_SUPPORT` 并写明。
- `ThreadSelf`：无法提供时返回 `nullptr`（none 后端的行为）。
- 优先级：`XH_OS_Priority` 是 1..48 的有序档位；目标 OS 档位更少时做保序映射（参考 libxr 的 5 档分段映射），并在文档给出映射表。

### 3.5 信号量

- `SemCreate(initial, max)`：`max == 0` 时上限 = `initial == 0 ? 1 : initial + 1`；`initial > max` 返回 `nullptr`；池满 / 无内存返回 `nullptr`。
- `SemWait(sem, timeout_ms)`：计数为 0 时按 `timeout_ms` 阻塞并最终返回 `XH_STATUS_TIMEOUT`；`timeout_ms == XH_OS_WAIT_FOREVER`（0xFFFFFFFF）为永久等待；无阻塞能力（裸机型）时计数为 0 立即 `XH_STATUS_TIMEOUT`；`sem == nullptr` 返回 `XH_STATUS_PTR_NULL`。
- `SemPost`：线程上下文释放；已满返回 `XH_STATUS_FULL`。
- `SemPostFromISR`：ISR 内**唯一**允许的释放路径。`woken` 非空时写入是否需要上下文切换——目标 OS 若自带 ISR 语义（如 CMSIS-RTOS2、LibXR 的 `PostFromCallback`），写 `false`；若需要调用方手工切换（如 FreeRTOS `portYIELD_FROM_ISR`），内部完成切换并写真实值。实现完必须同时支持线程与 ISR 上下文调用。
- `SemGetCount`：只读；`sem == nullptr` 返回 0。
- `SemDelete`：幂等（`nullptr` 安全），销毁后句柄不可再用。

### 3.6 互斥量

- `MutexLock`：支持时尽量带优先级继承（目标 OS 内核互斥量通常自带）；`timeout_ms` 语义同 `SemWait`；不支持阻塞时立即成功（none 的中断屏蔽模式），或返回 `XH_STATUS_NOT_SUPPORT`——选其一并写入文档。
- `MutexUnlock`：未持有时返回 `XH_STATUS_STATE_ERR`（none 后端行为）；不支持嵌套就不要允许嵌套。
- `MutexDelete`：`nullptr` 安全。

### 3.7 ISR 契约（对齐 api.md 第 6 节）

后端必须保证公开 API 的 ISR 规则成立：`TickGet`、`CycleCount`、`CyclesPerUs`、`CriticalEnter/Exit`、`SemPostFromISR`、`SemGetCount` 在 ISR 内可安全调用；其余 OS 抽象调用被业务禁止进 ISR，后端不必为其做 ISR 防御，但也不得使 ISR 内的合法调用产生隐式阻塞。

## 4. 注册到构建系统

`CMakeLists.txt` 中两处改动：

```cmake
# 1) 缓存变量的合法取值注释与 set_property 保持同步
set(XH_OS_BACKEND "cmsis_v2" CACHE STRING "OS backend: none | cmsis_v1 | cmsis_v2 | libxr | <name>")

# 2) BSP 源文件选择分支追加 elseif
elseif(XH_OS_BACKEND STREQUAL "<name>")
    set(XH_OS_BSP_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/BSP/src/<name>/xh_os_<name>.c)
```

约定：

- 后端源文件只编译进 `xhiber_os_bsp`，不碰接口层与 `xh_os.cpp`；
- 后端对外部框架的依赖一律经 `target_link_libraries(xhiber_os_bsp ...)` 建立（`PUBLIC` 导出包含路径，参考 libxr 分支对 `${XH_LIBXR_TARGET}` 的处理）；
- 目标 OS 需要 C++ 标准高于 17 时，照抄 libxr 分支对 `xhiber_os_bsp` 单独 `set_target_properties` 抬标的做法，不要改全局；
- 需要宿主提供的东西（头文件路径、编译宏）优先通过链接既有目标继承（参考 `if(TARGET stm32cubemx)` 分支），其次再加自己的缓存变量。

## 5. 句柄与内存模式

四种现有后端展示了三种合法模式，新后端择一：

| 模式 | 代表 | 要点 |
|---|---|---|
| 直接透传内核句柄 | cmsis_v1 / cmsis_v2 | `XH_OS_Thread` 就是 `TaskHandle_t` / `osThreadId_t` 的指针互转，不 dereference；零额外分配 |
| 静态池 | none | 句柄指向池内槽位；容量上限是后端属性，必须写进文档（none：8 信号量 / 4 互斥量） |
| 包装对象 | libxr | 句柄指向 `new` 出的 `{内核对象指针}` 小结构；`Delete` 时只 `delete` 指针（**不要**手写调用析构再 delete——会双重释放）；需要长期持有 `ThreadSelf` 结果时注意它可能指向静态存储（libxr 模式），文档必须写明"勿长期持有" |

无论哪种模式，句柄对公开 API 侧永远是不透明指针；四种后端 ABI 一致由这一层保证。

## 6. 实现顺序建议

1. `GetStyle` / `Init` / `IsRunning` —— 先让链接通过、风格可查询。
2. `CriticalEnter/Exit` / `TickGet` —— 通常直接转调 `XH_IrqSave` 与内核 tick。
3. 信号量（含 `PostFromISR` 的 `*woken` 语义）—— 业务最先用到的原语。
4. 互斥量、线程、`Delay` / `Yield`。
5. 每完成一组就对照第 3 节契约逐条核对返回值与边界（`nullptr` 参数、`WAIT_FOREVER`、`max == 0`、调度器未启动）。

## 7. 移植完成核对清单

- [ ] 23 个 `XH_OS_BSP_*` 全部有定义，链接无未定义符号（含 C 兼容层与 C++ 权威接口两条调用路径）。
- [ ] `XH_OS_Style` 枚举已追加新值且未改动已有数值。
- [ ] `Init` 幂等；`cfg->tick_fn` 的消费策略已写入文档。
- [ ] 周期计数两原语满足第 3.2 节契约：有 DWT 时幂等使能 + `SystemCoreClock / 1e6` 换算（为 0 时返回 1）；无 DWT 时微秒退化；无时基返回 0。
- [ ] `max == 0` → `initial + 1`（`initial == 0` → 1）；`initial > max` → `nullptr`。
- [ ] `WAIT_FOREVER` / 有限超时 / 零计数三条等待路径行为正确；无阻塞能力时立即 `TIMEOUT`。
- [ ] `PostFromISR` 在 ISR 内可安全调用且 `*woken` 语义已写入文档。
- [ ] `Delay` 在调度器未运行时静默返回。
- [ ] `stack_size` 的字节语义与默认值已写入文档；`stack_in_ccm` 是否生效已写明。
- [ ] 优先级映射表已写入文档（目标 OS 档位少于 7 档时保序）。
- [ ] CMake 分支、`XH_OS_BACKEND` 取值注释、README 后端表三处同步更新。
- [ ] 容量上限 / 不生效字段 / 不支持的操作（`NOT_SUPPORT` 路径）全部写入文档。

## 8. 相关文档

- 公开 API 与 ISR 规则：[api.md](api.md)
- 配置与各后端限制：[config.md](config.md)
- 构建系统结构：[integration.md](integration.md)
