# API 参考

X-HiBer-OS 的公开 API 分为四块：公共定义（`xh_def.h`）、OS 抽象（`xh_os.hpp` 为 C++ 权威接口，`xh_os.h` 为 C 兼容层）、SPSC 环形缓冲（`xh_ring.h` / `xh_ring.hpp`）、侵入式链表（`xh_list.h` / `xh_list.hpp`）。

分层结构：

```
C++ 权威接口   xh_os.hpp    XH::OS::v1::{System, Time, Critical, Thread, Semaphore, Mutex}
C 兼容层      xh_os.h      XH_OS_v1_*（浅封装，转调上面的类）
后端原语      xh_os_bsp.h  XH_OS_BSP_*（内部接口，仅后端实现使用，外部勿包含）
```

C 工程总入口 `xh_base.h`（引入 `xh_def.h` / `xh_os.h` / `xh_ring.h` / `xh_list.h`）；C++ 工程总入口 `xh_base.hpp`（在 C ABI 之上另引入 `xh_ring.hpp` / `xh_list.hpp`）。

所有 OS 抽象函数的返回值均为 `XH_Status`（除非另有标注），句柄均为不透明指针，四种后端间一致。

---

## 1. 公共定义（xh_def.h）

### 1.1 版本

| 条目 | 说明 |
|---|---|
| `XH_Base_Version(void)` | 返回版本字符串 `"0.1.0"`，不分配内存 |
| `XH_Base_VersionConst` | 编译期常量：`XH_BASE_VERSION_MAJOR = 0`、`XH_BASE_VERSION_MINOR = 1`、`XH_BASE_VERSION_PATCH = 0` |

### 1.2 状态码 XH_Status

底层类型固定 `int32_t`（跨文件 ABI 稳定，可安全用于 packed 结构）。约定：**正值 = 非终态（进行中）、0 = 成功、负值 = 失败原因**；数值语义与 LibXR ErrorCode 对齐，便于互译。

| 枚举值 | 数值 | 含义 |
|---|---|---|
| `XH_STATUS_PENDING` | 1 | 操作进行中 |
| `XH_STATUS_OK` | 0 | 成功 |
| `XH_STATUS_FAILED` | -1 | 未分类失败 |
| `XH_STATUS_INIT_ERR` | -2 | 初始化错误 |
| `XH_STATUS_ARG_ERR` | -3 | 参数错误 |
| `XH_STATUS_STATE_ERR` | -4 | 状态错误 |
| `XH_STATUS_SIZE_ERR` | -5 | 尺寸不符 |
| `XH_STATUS_CHECK_ERR` | -6 | 校验失败 |
| `XH_STATUS_NOT_SUPPORT` | -7 | 不支持该功能 |
| `XH_STATUS_NOT_FOUND` | -8 | 对象不存在 |
| `XH_STATUS_NO_RESPONSE` | -9 | 无响应 |
| `XH_STATUS_NO_MEM` | -10 | 内存不足 |
| `XH_STATUS_NO_BUFF` | -11 | 缓冲不足 |
| `XH_STATUS_TIMEOUT` | -12 | 超时 |
| `XH_STATUS_EMPTY` | -13 | 数据为空 |
| `XH_STATUS_FULL` | -14 | 已满 |
| `XH_STATUS_BUSY` | -15 | 忙 |
| `XH_STATUS_PTR_NULL` | -16 | 空指针 |
| `XH_STATUS_OUT_OF_RANGE` | -17 | 越界 |

辅助函数：

```c
const char *XH_Base_StatusToString(XH_Status status);  /* "OK"/"TIMEOUT"/... 不分配内存，ISR/日志安全 */
static inline bool XH_Base_StatusIsOk(XH_Status status);     /* == 0 */
static inline bool XH_Base_StatusIsError(XH_Status status);  /* < 0 */
```

### 1.3 编译期工具（inline 函数）

| 函数 | 语义 |
|---|---|
| `XH_IsPow2(uint32_t)` | 是否为 2 的幂 |
| `XH_MaskU32(uint32_t bits)` | 低位掩码，`bits >= 32` 返回全 1 |
| `XH_Pow2Ceil(uint32_t)` | 向上取整到 2 的幂；0 → 1 |

C++ 下以上为 `constexpr`（`XH_INLINE_FN`），C 下为 `static inline`。

### 1.4 内存屏障与中断屏蔽

| 函数 | 语义 |
|---|---|
| `XH_CompilerBarrier(void)` | 编译器屏障，阻止重排访存 |
| `XH_Dmb(void)` | 数据内存屏障；ARMv7-M 上生成单条 DMB（约 1~2 周期），其他平台退化为 `atomic_thread_fence(seq_cst)` |
| `XH_IrqSave(void)` | 保存 PRIMASK 并屏蔽中断，返回令牌 |
| `XH_IrqRestore(uint32_t token)` | 恢复保存的中断状态；非 ARM 平台为空操作 |

### 1.5 断言

| 宏 | 生效条件 | 用途 |
|---|---|---|
| `XH_ASSERT(expr)` | 仅调试构建（定义了 `DEBUG` 或 `XH_DEBUG`，即 `XH_ASSERT_ENABLE=1`）；发布版零开销 | 一般内部不变量 |
| `XH_REQUIRE(expr)` | 默认始终有效；极端性能场景可用 `XH_REQUIRE_ENABLE=0` 关闭 | 出错必须立刻发现的契约检查 |

断言失败统一进入弱符号 `void XH_Base_AssertFailed(const char *file, int line, const char *expr)`；默认实现屏蔽中断后死循环（等待调试器或看门狗复位），应用可提供同名强符号覆盖（例如串口打印后复位）。

另有编译器属性宏 `XH_PACKED` / `XH_ALIGNAS` / `XH_NOINLINE` / `XH_ALWAYS_INLINE` / `XH_WEAK` / `XH_USED` / `XH_SECTION` / `XH_LIKELY` / `XH_UNLIKELY` 与数值工具宏 `XH_ARRAY_SIZE` / `XH_MIN` / `XH_MAX` / `XH_CLAMP`，语义与命名惯例一致，非 ARM/GCC 平台退化为空或直传。

---

## 2. OS 抽象 —— C++ 权威接口（xh_os.hpp）

命名空间 `XH::OS::v1`（`v1` 为 `inline namespace`，是当前默认 API 版本）。约定：无虚函数、无异常、无 RTTI、无动态分配；对象即实例，句柄内嵌在对象里；后端由链接期决定，接口不感知。

### 2.1 System

```cpp
class System {
 public:
  static XH_Status Init(const XH_OS_Config *cfg = nullptr);
  static XH_OS_Style Style();
  static bool IsRunning();
};
```

| 方法 | 语义 |
|---|---|
| `Init(cfg)` | 初始化抽象层；调度器启动前调用一次，**幂等可重复**。`cfg` 为 `nullptr` 用缺省（`tick_fn = nullptr`） |
| `Style()` | 当前链接的后端风格：`XH_OS_STYLE_NONE` / `XH_OS_STYLE_CMSIS_V1` / `XH_OS_STYLE_CMSIS_V2` / `XH_OS_STYLE_LIBXR` |
| `IsRunning()` | 调度器是否已运行；none 后端恒 `false` |

`XH_OS_Config` 仅一个字段 `uint32_t (*tick_fn)(void)`：none 后端的唯一时间基准（缺省时 `TickGet` 恒 0、`Delay` 立即返回）；libxr 后端优先采用（缺省退回 `LibXR::Thread::GetTime()`）；两个 CMSIS 后端忽略。

### 2.2 Time

```cpp
class Time {
 public:
  static uint32_t Millis();
  static uint32_t Cycles();
  static uint32_t CyclesPerUs();
  static void Delay(uint32_t ms);
  static void Yield();
};
```

| 方法 | 语义 |
|---|---|
| `Millis()` | 毫秒计数（自启动起，32 位环绕） |
| `Cycles()` | 空闲递增的周期计数（自启动起，32 位环绕；ISR 安全，无锁） |
| `CyclesPerUs()` | 微秒换算系数：微秒 = `Cycles()` 差值 / 本值；完全无时间基准返回 0 |
| `Delay(ms)` | 毫秒延时。none：基于 `tick_fn` 忙等，无 tick 源立即返回；cmsis_v1/v2/libxr：调度器运行时阻塞，未启动时静默返回 |
| `Yield()` | 让出 CPU；none 为空操作 |

周期计数（`Cycles()` / `CyclesPerUs()`，C 兼容层对应 `XH_OS_v1_CycleCount` / `XH_OS_v1_CyclesPerUs`）：

- **真周期计数**：Cortex-M3/M4/M7（含 ARMv8-M Mainline）上为 DWT `CYCCNT`，单位为 CPU 周期，函数内部幂等使能 `DEMCR.TRCENA` 与 `DWT.CYCCNTENA`（只做一次），调用方无需任何初始化；换算系数 = `SystemCoreClock / 1e6`（时钟初始化前 `SystemCoreClock` 为 0 时返回 1，首次读到有效时钟后固定）。
- **微秒退化**：没有硬件周期计数器的环境（Cortex-M0/M0+、非 ARM 目标）计数单位已是微秒，换算系数恒为 1。
- **无时间基准**：`CyclesPerUs()` 返回 0，调用方必须判 0 后再使用差值，判 0 前不得做除法。
- **32 位回绕**：回绕处理由调用方用无符号差值完成：`elapsed = now - start`（`uint32_t` 语义下回绕自动正确）。真周期计数 @168 MHz 约 **25.6 s** 回绕一次；测量长间隔请改用 `Millis()`。
- 两函数均 ISR 安全：只读寄存器 / 只读 tick，无锁。

| 调用 | cmsis_v2 | cmsis_v1 | none | libxr |
|---|---|---|---|---|
| `Cycles()` | DWT `CYCCNT` | DWT `CYCCNT` | `TickGet() * 1000`（微秒） | 有 CMSIS 设备头时 DWT `CYCCNT`，否则 `tick_fn() * 1000`（微秒） |
| `CyclesPerUs()` | `SystemCoreClock / 1e6` | 同左 | 1（无 `tick_fn` 时 0） | 同 cmsis 后端；退化时 1（无 `tick_fn` 时 0） |

### 2.3 Critical

```cpp
class Critical {
 public:
  static uint32_t Enter();
  static void Exit(uint32_t token);
  class Guard { /* RAII：构造进入，析构退出，不可拷贝 */ };
};
```

- `Enter()` 保存并屏蔽中断（PRIMASK），返回令牌，必须**原样**传回 `Exit(token)`；线程与 ISR 均可调用。
- `Guard` 为作用域守卫：`{ XH::OS::Critical::Guard guard; ... }`。
- 使用规则：临界区内禁止阻塞调用；单次应保持在几十微秒以内，否则推迟 SysTick 造成 tick 丢失。

### 2.4 Thread

```cpp
class Thread {
 public:
  XH_Status Create(const char *name, XH_OS_ThreadFn fn, void *arg,
                   uint32_t stack_size = 0u,
                   XH_OS_Priority priority = XH_OS_PRIO_NORMAL);
  XH_Status Terminate();
  XH_OS_Thread Handle() const;
  static Thread Self();
};
```

| 方法 | 语义 |
|---|---|
| `Create(...)` | 创建并启动线程。`name` 可为 `nullptr`；`stack_size = 0` 用后端默认栈（cmsis_v1：`configMINIMAL_STACK_SIZE * sizeof(StackType_t)`；libxr：1024 字节；cmsis_v2：CMSIS 默认）。**注意**：此方法固定以 `stack_in_ccm = false` 走普通路径，CCM 栈只能经 C 兼容层使用 |
| `Terminate()` | 终止线程，含自身（终止自身后不返回） |
| `Handle()` | 底层不透明句柄 |
| `Self()` | 当前线程；none 后端返回空对象 |

优先级 `XH_OS_Priority` 与 CMSIS 数值对齐：

| 枚举 | 数值 |
|---|---|
| `XH_OS_PRIO_IDLE` | 1 |
| `XH_OS_PRIO_LOW` | 8 |
| `XH_OS_PRIO_BELOW_NORMAL` | 16 |
| `XH_OS_PRIO_NORMAL` | 24 |
| `XH_OS_PRIO_ABOVE_NORMAL` | 32 |
| `XH_OS_PRIO_HIGH` | 40 |
| `XH_OS_PRIO_REALTIME` | 48 |

后端映射：cmsis_v2 直接作为 `osPriority_t`；cmsis_v1 线性映射到 0..`configMAX_PRIORITIES-1`（相对顺序在任何配置下成立）；none 忽略；libxr 映射到 5 档（≥`REALTIME`→`REALTIME`，≥`ABOVE_NORMAL`→`HIGH`，≥`NORMAL`→`MEDIUM`，>`IDLE`→`LOW`，其余→`IDLE`）。

超时统一约定：`XH_OS_WAIT_FOREVER`（`0xFFFFFFFF`）为永久等待；none 后端一律按非阻塞处理。

### 2.5 Semaphore

```cpp
class Semaphore {
 public:
  XH_Status Create(uint32_t initial, uint32_t max = 0u);
  XH_Status Wait(uint32_t timeout_ms);
  XH_Status Post();
  XH_Status PostFromISR(bool *woken = nullptr);
  uint32_t Count() const;
  void Delete();
  XH_OS_Sem Handle() const;
};
```

| 方法 | 语义 |
|---|---|
| `Create(initial, max)` | 计数信号量。`max = 0` 表示上限 = `initial + 1`（二值信号量习惯用法：`Create(0)`）；`initial > max` 创建失败返回 `XH_STATUS_NO_MEM`，句柄保持 `nullptr` |
| `Wait(timeout_ms)` | 等待；返回 OK / TIMEOUT / STATE_ERR。none：计数为 0 立即 `XH_STATUS_TIMEOUT` |
| `Post()` | 线程上下文释放；已满返回 `XH_STATUS_FULL` |
| `PostFromISR(woken)` | **ISR 上下文唯一正确的释放路径**。`woken` 非空时写入"是否需要上下文切换"：cmsis_v1 写真实值且内部执行 `portYIELD_FROM_ISR`；cmsis_v2 / none / libxr 恒写 `false`（框架内部处理切换） |
| `Count()` | 当前计数（调试/统计用） |
| `Delete()` | 显式销毁。类**不提供析构函数**：句柄可能被多处持有，自动删除会制造悬空句柄 |

### 2.6 Mutex

```cpp
class Mutex {
 public:
  XH_Status Create();
  XH_Status Lock(uint32_t timeout_ms);
  XH_Status Unlock();
  void Delete();
  XH_OS_Mutex Handle() const;
};
```

- cmsis_v1 / cmsis_v2：内核互斥量，自带优先级继承。
- none：可嵌套中断屏蔽，`Lock` 恒成功（超时被忽略），`Unlock` 在未持有时返回 `XH_STATUS_STATE_ERR`。
- libxr：`Lock(WAIT_FOREVER)` 走 `LibXR::Mutex::Lock()`；有限超时为 `TryLock` + 1 ms `Sleep` 轮询实现（超时精度 1 ms，等待期间让出 CPU）。
- 与 `Semaphore` 相同，**无析构**，销毁必须显式 `Delete()`。

### 2.7 线程栈供给钩子（弱符号）

```c
void *XH_OS_v1_AllocThreadStack(uint32_t size);
```

默认实现返回 `nullptr`（交给 RTOS 自行分配）。应用或 CCM 库提供同名强符号可把线程栈放入 CCM RAM：仅 **cmsis_v2** 后端消费该钩子，且要求 `ThreadCfg.stack_size != 0` 且 `stack_in_ccm = true`（只能经 C 兼容层传入，见 3.3）。返回非空时内存生命周期必须覆盖线程全程，由应用负责释放。

---

## 3. OS 抽象 —— C 兼容层（xh_os.h）

全部函数为 C++ 权威接口的浅封装转调，语义与第 2 节一一对应，纯 C 编译单元直接可用。

### 3.1 系统与时间

```c
XH_OS_Style XH_OS_v1_GetStyle(void);
XH_Status   XH_OS_v1_Init(const XH_OS_Config *cfg);
bool        XH_OS_v1_IsRunning(void);
uint32_t    XH_OS_v1_TickGet(void);
uint32_t    XH_OS_v1_CycleCount(void);
uint32_t    XH_OS_v1_CyclesPerUs(void);
void        XH_OS_v1_Delay(uint32_t ms);
void        XH_OS_v1_Yield(void);
```

`XH_OS_v1_CycleCount` / `XH_OS_v1_CyclesPerUs` 的语义、退化规则与四后端取值见第 2.2 节。

### 3.2 临界区

```c
uint32_t XH_OS_v1_CriticalEnter(void);
void     XH_OS_v1_CriticalExit(uint32_t token);
```

### 3.3 线程

```c
typedef struct XH_OS_ThreadCfg {
  const char *name;      /* 可为 NULL */
  uint32_t stack_size;    /* 字节；0 = 后端默认 */
  XH_OS_Priority priority;
  bool stack_in_ccm;      /* 仅 cmsis_v2 且应用提供 AllocThreadStack 时生效 */
} XH_OS_ThreadCfg;

XH_Status XH_OS_v1_ThreadCreate(const XH_OS_ThreadCfg *cfg,
                                XH_OS_ThreadFn fn, void *arg,
                                XH_OS_Thread *out);
XH_Status XH_OS_v1_ThreadTerminate(XH_OS_Thread thread);
XH_OS_Thread XH_OS_v1_ThreadSelf(void);
```

`cfg` 传 `nullptr` 时使用默认（`name = nullptr`、栈 0、`XH_OS_PRIO_NORMAL`、`stack_in_ccm = false`）。C 兼容层把 `stack_in_ccm` 等**全部字段原样透传**给后端，因此 CCM 栈只能走这条路径。

### 3.4 计数信号量

```c
XH_OS_Sem XH_OS_v1_SemCreate(uint32_t initial, uint32_t max);
XH_Status XH_OS_v1_SemWait(XH_OS_Sem sem, uint32_t timeout_ms);
XH_Status XH_OS_v1_SemPost(XH_OS_Sem sem);
XH_Status XH_OS_v1_SemPostFromISR(XH_OS_Sem sem, bool *woken);
uint32_t  XH_OS_v1_SemGetCount(XH_OS_Sem sem);
void      XH_OS_v1_SemDelete(XH_OS_Sem sem);
```

### 3.5 互斥量

```c
XH_OS_Mutex XH_OS_v1_MutexCreate(void);
XH_Status    XH_OS_v1_MutexLock(XH_OS_Mutex mutex, uint32_t timeout_ms);
XH_Status    XH_OS_v1_MutexUnlock(XH_OS_Mutex mutex);
void         XH_OS_v1_MutexDelete(XH_OS_Mutex mutex);
```

---

## 4. SPSC 环形缓冲（xh_ring.h / xh_ring.hpp）

### 4.1 C ABI：XH_Base_ByteRing

```c
typedef struct XH_Base_ByteRing {
  uint8_t *buf;           /* 调用方提供的内存 */
  uint32_t mask;          /* capacity - 1 */
  volatile uint32_t head; /* 生产者写 */
  volatile uint32_t tail; /* 消费者写 */
} XH_Base_ByteRing;
```

| 函数 | 语义 |
|---|---|
| `XH_Base_ByteRingInit(r, mem, cap)` | 初始化；`cap` 向下取整到 2 的幂（最小 2）。返回 OK / PTR_NULL / ARG_ERR（`cap < 2`）/ SIZE_ERR |
| `XH_Base_ByteRingCapacity(r)` | 实际容量（2 的幂） |
| `XH_Base_ByteRingSize(r)` / `Free(r)` | 当前可读 / 可写字节数 |
| `XH_Base_ByteRingIsEmpty(r)` / `IsFull(r)` | 空满判断 |
| `XH_Base_ByteRingWritePtr(r, &contig)` | 生产者侧：取连续可写区间（不跨回绕点）；返回写指针，空间为 0 返回 NULL |
| `XH_Base_ByteRingCommitWrite(r, n)` | 提交已写入的 n 字节（发布点带 DMB） |
| `XH_Base_ByteRingReadPtr(r, &contig)` | 消费者侧：取连续可读区间；返回读指针，数据为 0 返回 NULL |
| `XH_Base_ByteRingConsume(r, n)` | 消费已读走的 n 字节 |
| `XH_Base_ByteRingWrite(r, src, n)` | 批量写入，返回实际写入字节数（空间不足时只写入能容纳的部分） |
| `XH_Base_ByteRingRead(r, dst, n)` | 批量读出并消费，返回实际读出字节数 |
| `XH_Base_ByteRingPeek(r, dst, n)` | 读出但不消费；返回实际读出字节数 |
| `XH_Base_ByteRingClear(r)` | 丢弃全部已排队数据（`tail = head`） |
| `XH_Base_ByteRingDrop(r, n)` | 丢弃 n 字节（不超过当前可读） |

使用规则：

- **单生产者 / 单消费者**：生产者只写 `head`，消费者只写 `tail`，两侧无需加锁。多个生产者或多个消费者必须在外层互斥（例如临界区）。
- 零拷贝区间用法（适合 DMA 与集中拷贝）：`WritePtr` → 直接写入 → `CommitWrite`；`ReadPtr` → 直接读取 → `Consume`。提交/消费点内建 DMB，保证"数据先于索引可见"。
- 结构不持有缓冲内存，`mem` 由调用方提供（可放入 CCM）；`head/tail` 是单调递增字节计数，实际下标 = 计数 & mask，无除法。

### 4.2 C++ 视图

`XH_Base_StaticByteRing<N>`（`xh_ring.hpp`）：缓冲内嵌的定长字节环，`N ≥ 2`（编译期断言），可整体放入 CCM；提供 `Write / Read / Size / Free / Empty / Full / Clear`，`operator->` 直通内部 `XH_Base_ByteRing`。

`XH_Base_SpscRing<T, N>`：定长元素环。约束（均为编译期断言）：`N` 为 ≥ 2 的 2 的幂；`T` 必须平凡可拷贝（trivially copyable）。

| 方法 | 侧 | 语义 |
|---|---|---|
| `Push(const T&)` | 生产者 | 写入一个元素；满返回 false |
| `PushBulk(const T*, count)` | 生产者 | 批量写入，返回实际写入数 |
| `Pop(T*)` | 消费者 | 取出最早元素；空返回 false |
| `Peek(T*)` | 消费者 | 窥视最早元素，不消费 |
| `Drop(n)` | 消费者 | 跳过 n 个元素（上限为当前长度） |
| `Size / Free / Capacity / Empty / Full` | 两侧 | 查询 |
| `Clear()` | — | `tail = head`；仅在生产者或消费者一方、且对端已停止时使用 |

与字节环相同的一进一出纪律：生产者/消费者各占一端，不得跨端调用。

---

## 5. 侵入式链表（xh_list.h / xh_list.hpp）

带哨兵的循环双向链表，`count` 字段维护长度（O(1) 查询）；节点内嵌在调用方对象中，链表零分配、不持有对象内存。

### 5.1 C ABI

```c
typedef struct XH_Base_ListNode { struct XH_Base_ListNode *prev, *next; } XH_Base_ListNode;
typedef struct XH_Base_List { XH_Base_ListNode head; uint32_t count; } XH_Base_List;
```

| 函数 | 语义 |
|---|---|
| `XH_Base_ListNodeInit(node)` | 节点复位为未挂载（prev/next 置 NULL） |
| `XH_Base_ListNodeIsLinked(node)` | 是否已挂载到某个链表 |
| `XH_Base_ListInit(list)` | 初始化空链表 |
| `XH_Base_ListIsEmpty(list)` / `ListSize(list)` | 空判断 / 长度 |
| `XH_Base_ListInsertTail(list, node)` | 尾插 |
| `XH_Base_ListInsertHead(list, node)` | 头插 |
| `XH_Base_ListRemove(list, node)` | 摘除；未挂载时空操作 |
| `XH_Base_ListTakeHead(list)` / `TakeTail(list)` | 摘除并返回首/尾节点（节点复位为未挂载）；空表返回 NULL |
| `XH_Base_ListFirst(list)` / `Last(list)` | 首/尾节点（不移除）；空表返回 NULL |
| `XH_Base_ListNext(list, node)` / `Prev(list, node)` | 后继/前驱，哨兵视作空（返回 NULL） |
| `XH_Base_ListIndexOf(list, node)` | 节点序号（0 起，O(n) 遍历）；未找到返回 -1 |

使用规则：同一节点重复插入前必须先 `XH_Base_ListRemove`（对已挂载节点调用 Insert 是静默空操作，不会重复挂载也不会报错）。

### 5.2 C++ 视图：XH_Base_IntrusiveList&lt;T&gt;

`T` 必须派生自（或内嵌后转换为）`XH_Base_ListNode`（编译期断言）；不可拷贝。

```cpp
struct Channel : XH_Base_ListNode { /* ... */ };

XH_Base_IntrusiveList<Channel> chans;
chans.PushBack(&ch);
Channel *c = chans.PopFront();
```

| 方法 | 语义 |
|---|---|
| `PushBack(T*)` / `PushFront(T*)` | 尾插 / 头插 |
| `Remove(T*)` | 摘除；返回是否确实在链表中 |
| `PopFront()` / `PopBack()` | 摘除并返回首/尾；空返回 `nullptr` |
| `Front()` / `Back()` | 首/尾（不移除） |
| `Next(T*)` | 迭代访问后继（哨兵视作空） |
| `Empty()` / `Size()` | 查询 |
| `Raw()` | 取内部 `XH_Base_List*` |

---

## 6. ISR 使用规则总表

| 允许在 ISR 内调用 | 禁止在 ISR 内调用 |
|---|---|
| `XH_OS_v1_SemPostFromISR`（ISR 内唯一正确的信号量释放路径） | `XH_OS_v1_SemPost`、`XH_OS_v1_SemWait`、`XH_OS_v1_SemCreate`、`XH_OS_v1_SemDelete` |
| `XH_OS_v1_CriticalEnter` / `CriticalExit`（PRIMASK，线程与 ISR 语义一致） | `XH_OS_v1_Delay`、`XH_OS_v1_Yield` |
| `XH_OS_v1_TickGet`、`XH_OS_v1_CycleCount`、`XH_OS_v1_CyclesPerUs`、`XH_OS_v1_SemGetCount` | `XH_OS_v1_ThreadCreate`、`ThreadTerminate`、`ThreadSelf` |
| 环形缓冲全部函数（按 SPSC 纪律） | `XH_OS_v1_MutexCreate` / `Lock` / `Unlock` / `Delete` |
| 链表全部函数（需外部保证无并发访问） | `XH_OS_v1_Init` |
| `XH_Base_StatusToString`、`XH_Base_Version`、`xh_def.h` 全部 inline 工具 | 任何在临界区内阻塞的调用 |

---

## 7. 后端语义差异速查

| 调用 | cmsis_v2 | cmsis_v1 | none | libxr |
|---|---|---|---|---|
| `TickGet` | `osKernelGetTickCount` | `xTaskGetTickCount` | `tick_fn()`（无则 0） | `tick_fn` 优先，否则 `LibXR::Thread::GetTime()` |
| `CycleCount` | DWT `CYCCNT`（M3/M4/M7；无 DWT 目标退化为 `TickGet() * 1000` 微秒） | 同左 | `TickGet() * 1000`（微秒） | 有 CMSIS 设备头时 DWT `CYCCNT`；否则 `tick_fn() * 1000`（微秒，不依赖 LibXR Timebase） |
| `CyclesPerUs` | `SystemCoreClock / 1e6`（为 0 时返回 1） | 同左 | 1；无 `tick_fn` 时 0 | 同 cmsis 后端；退化时 1，无 `tick_fn` 时 0 |
| `Delay`（调度器运行） | `osDelay` | `vTaskDelay(pdMS_TO_TICKS(ms))` | 忙等 `tick_fn` | `LibXR::Thread::Sleep` |
| `Delay`（调度器未启动） | 静默返回 | 静默返回 | 见左列 none 规则 | 静默返回 |
| `IsRunning` | `osKernelGetState() == osKernelRunning` | `xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED` | 恒 false | 同 cmsis_v1 |
| 状态码映射 | `osErrorTimeout/osErrorResource → TIMEOUT`、`osErrorParameter → ARG_ERR`、`osErrorNoMemory → NO_MEM`、`osErrorISR → STATE_ERR` | `pdFALSE → TIMEOUT/FULL/STATE_ERR` | 直接语义 | LibXR ErrorCode 逐项映射（OK/TIMEOUT/ARG_ERR/STATE_ERR/NO_MEM/NOT_SUPPORT） |
| 信号量 `max==1` | 计数信号量 | 二值信号量（`xSemaphoreCreateBinary`） | 计数信号量 | 计数信号量（`max` 被忽略） |
| `Mutex` 优先级继承 | 内核提供 | 内核提供 | 不适用（中断屏蔽） | 由 LibXR 实现 |

---

## 8. 相关文档

- 配置项与各后端内在限制：[config.md](config.md)
- 集成与构建系统：[integration.md](integration.md)
- 新增后端移植指南：[porting.md](porting.md)
- 入门步骤：[quickstart.md](quickstart.md)
