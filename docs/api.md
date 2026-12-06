# 接口参考

## 状态码 `XH_Status`

定义于 `xh_def.h`，底层类型 `int32_t`。

| 值 | 名称 | 含义 |
| --- | --- | --- |
| 1 | `XH_STATUS_PENDING` | 操作进行中 |
| 0 | `XH_STATUS_OK` | 成功 |
| -1 | `XH_STATUS_FAILED` | 未分类失败 |
| -2 | `XH_STATUS_INIT_ERR` | 初始化错误 |
| -3 | `XH_STATUS_ARG_ERR` | 参数错误 |
| -4 | `XH_STATUS_STATE_ERR` | 状态错误 |
| -5 | `XH_STATUS_SIZE_ERR` | 尺寸不符 |
| -6 | `XH_STATUS_CHECK_ERR` | 校验失败 |
| -7 | `XH_STATUS_NOT_SUPPORT` | 不支持该功能 |
| -8 | `XH_STATUS_NOT_FOUND` | 对象不存在 |
| -9 | `XH_STATUS_NO_RESPONSE` | 无响应 |
| -10 | `XH_STATUS_NO_MEM` | 内存不足 |
| -11 | `XH_STATUS_NO_BUFF` | 缓冲不足 |
| -12 | `XH_STATUS_TIMEOUT` | 超时 |
| -13 | `XH_STATUS_EMPTY` | 数据为空 |
| -14 | `XH_STATUS_FULL` | 已满 |
| -15 | `XH_STATUS_BUSY` | 忙 |
| -16 | `XH_STATUS_PTR_NULL` | 空指针 |
| -17 | `XH_STATUS_OUT_OF_RANGE` | 越界 |

```c
const char *XH_Base_StatusToString(XH_Status status);   // 常量字符串，可用于日志
bool XH_Base_StatusIsOk(XH_Status status);
bool XH_Base_StatusIsError(XH_Status status);
const char *XH_Base_Version(void);                      // "0.1.0"
```

数值语义与 LibXR `ErrorCode` 对齐，便于两套代码互译。

## 环形缓冲 `XH_Base_ByteRing`

定义于 `xh_ring.h`。单生产者/单消费者，容量为 2 的幂。

```c
typedef struct XH_Base_ByteRing {
  uint8_t *buf;
  uint32_t mask;
  volatile uint32_t head;   /* 生产者写 */
  volatile uint32_t tail;   /* 消费者写 */
} XH_Base_ByteRing;
```

| 函数 | 说明 |
| --- | --- |
| `XH_Status XH_Base_ByteRingInit(r, mem, cap)` | 初始化；`cap` 向下取整到 2 的幂，最小 2 |
| `uint32_t XH_Base_ByteRingCapacity(r)` | 实际容量 |
| `uint32_t XH_Base_ByteRingSize(r)` / `Free(r)` | 已用 / 空闲字节 |
| `bool IsEmpty(r)` / `IsFull(r)` | 空 / 满 |
| `uint8_t *WritePtr(r, &contig)` | 连续可写区间（不跨回绕点） |
| `void CommitWrite(r, n)` | 提交写入 |
| `const uint8_t *ReadPtr(r, &contig)` | 连续可读区间 |
| `void Consume(r, n)` | 消费已读数据 |
| `uint32_t Write(r, src, n)` / `Read(r, dst, n)` | 批量读写，返回实际字节数 |
| `uint32_t Peek(r, dst, n)` | 读但不消费 |
| `void Clear(r)` / `Drop(r, n)` | 清空 / 丢弃 n 字节 |

**使用纪律**：同一时刻只能有一个生产者和一个消费者；多生产者需在调用方加临界区。

### C++ 视图（`xh_ring.hpp`）

```cpp
XH_Base_StaticByteRing<512> ring;   // 缓冲内嵌，可整体放进 CCM
ring.Write("abc", 3);
```

```cpp
XH_Base_SpscRing<Msg, 16> queue;    // N 必须是 2 的幂
queue.Push(msg);  queue.Pop(&msg);  queue.Peek(&msg);
queue.PushBulk(arr, n);  queue.Size();  queue.Free();
```

## 链表 `XH_Base_List`

定义于 `xh_list.h`。带哨兵的循环双向链表，节点由调用方内嵌。

```c
typedef struct XH_Base_ListNode { struct XH_Base_ListNode *prev, *next; } XH_Base_ListNode;
typedef struct XH_Base_List { XH_Base_ListNode head; uint32_t count; } XH_Base_List;
```

| 函数 | 说明 |
| --- | --- |
| `XH_Base_ListNodeInit(node)` | 节点复位为未挂载 |
| `XH_Base_ListNodeIsLinked(node)` | 是否已挂载 |
| `XH_Base_ListInit(list)` | 初始化空表 |
| `InsertTail` / `InsertHead` | 插入 |
| `Remove(list, node)` | 摘除 |
| `TakeHead` / `TakeTail` | 摘除并返回 |
| `First` / `Last` / `Next` / `Prev` | 遍历（到尾返回 `nullptr`） |
| `Size(list)` / `IsEmpty(list)` / `IndexOf(list, node)` | 查询 |

### C++ 视图（`xh_list.hpp`）

```cpp
struct Channel : XH_Base_ListNode { int id; };
XH_Base_IntrusiveList<Channel> list;
list.PushBack(&ch);
Channel *c = list.PopFront();
```

## OS 子系统 `xh_os.h`

后端由链接的 `xhiber_base_os_*` 库决定，接口完全一致。

### 初始化与查询

```c
XH_Status XH_OS_Init(const XH_OS_Config *cfg);   // tick_fn 仅 none 后端使用
XH_OS_Style XH_OS_GetStyle(void);                // NONE / CMSIS_V1 / CMSIS_V2
bool XH_OS_IsRunning(void);                      // 调度器是否已启动
```

### 时间

```c
uint32_t XH_OS_TickGet(void);      // ms
void XH_OS_Delay(uint32_t ms);
void XH_OS_Yield(void);
```

### 临界区

```c
uint32_t token = XH_OS_CriticalEnter();
/* 短小、无阻塞的代码 */
XH_OS_CriticalExit(token);
```

### 线程

```c
typedef struct XH_OS_ThreadCfg {
  const char *name;
  uint32_t stack_size;        // 字节；0 = 后端默认
  XH_OS_Priority priority;    // XH_OS_PRIO_IDLE(1) … REALTIME(48)
  bool stack_in_ccm;          // 仅 CMSIS_V2 + 提供 XH_OS_AllocThreadStack 时生效
} XH_OS_ThreadCfg;

XH_Status XH_OS_ThreadCreate(const XH_OS_ThreadCfg*, XH_OS_ThreadFn, void*, XH_OS_Thread*);
XH_Status XH_OS_ThreadTerminate(XH_OS_Thread);
XH_OS_Thread XH_OS_ThreadSelf(void);
```

### 信号量与互斥量

```c
XH_OS_Sem XH_OS_SemCreate(uint32_t initial, uint32_t max);
XH_Status XH_OS_SemWait(XH_OS_Sem, uint32_t timeout_ms);   // XH_OS_WAIT_FOREVER
XH_Status XH_OS_SemPost(XH_OS_Sem);
XH_Status XH_OS_SemPostFromISR(XH_OS_Sem, bool *woken);
uint32_t  XH_OS_SemGetCount(XH_OS_Sem);
void      XH_OS_SemDelete(XH_OS_Sem);

XH_OS_Mutex XH_OS_MutexCreate(void);
XH_Status    XH_OS_MutexLock(XH_OS_Mutex, uint32_t timeout_ms);
XH_Status    XH_OS_MutexUnlock(XH_OS_Mutex);
void         XH_OS_MutexDelete(XH_OS_Mutex);
```

`timeout_ms` 传 `0` 表示非阻塞尝试；传 `XH_OS_WAIT_FOREVER` 表示永久等待。

### 线程栈供给钩子

```c
void *XH_OS_AllocThreadStack(uint32_t size);   // 弱符号，默认返回 nullptr
```

应用或 `X-HiBer-CCM` 提供强符号实现后，`stack_in_ccm = true` 的线程栈会放到指定内存。

## 断言

```c
XH_ASSERT(expr);    // 仅 Debug（XH_ASSERT_ENABLE=1）有效
XH_REQUIRE(expr);   // 默认始终有效，可用 XH_REQUIRE_ENABLE=0 关闭
```

失败时调用弱符号 `XH_Base_AssertFailed(file, line, expr)`，默认关中断停机；应用可覆盖为断点或复位。
