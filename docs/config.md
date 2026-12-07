# 配置与约束

## 1. 编译期开关

| 名称 | 默认 | 说明 |
| --- | --- | --- |
| `XH_OS_BACKEND`（CMake） | `cmsis_v2` | OS 后端：`none` / `cmsis_v1` / `cmsis_v2` |
| `XH_OS_LIB_TYPE`（CMake） | `STATIC` | 库类型：`STATIC` / `OBJECT` |
| `XH_ASSERT_ENABLE` | Debug 时 1 | 关闭后 `XH_ASSERT` 零开销 |
| `XH_REQUIRE_ENABLE` | 1 | 设为 0 后 `XH_REQUIRE` 也零开销 |
| `XH_DEBUG` / `DEBUG` | 未定义 | 任一定义则默认打开 `XH_ASSERT` |

## 2. 无 RTOS 后端的容量上限

`xh_os_none.c` 用固定静态池实现信号量与互斥量：

| 项目 | 上限 |
| --- | --- |
| 信号量个数 | 8（`XH_OS_NONE_MAX_SEMS`） |
| 互斥量个数 | 4（`XH_OS_NONE_MAX_MUTEXES`） |
| 信号量计数 | 31 位 |

超过上限时 `XH_OS_SemCreate` / `XH_OS_MutexCreate` 返回 `nullptr`。

## 3. 中断与调度约束

- **临界区必须短**：三种后端的 `XH_OS_CriticalEnter` 都会屏蔽可屏蔽中断。
  在 FreeRTOS 下屏蔽超过一个 tick（1 ms）会丢 tick；建议单次临界区控制在几十微秒内。
- **ISR 内只调用 `*FromISR` 版本**：`XH_OS_SemPostFromISR` 可在中断中调用；
  `XH_OS_SemWait`、`XH_OS_Delay`、`XH_OS_ThreadCreate` 禁止在 ISR 中调用。
- **调度器未启动时的行为**：
  - `XH_OS_Delay` 为空操作（CMSIS 后端无法在内核启动前延时，请用 `HAL_Delay`）；
  - `XH_OS_SemWait` 退化为非阻塞查询；
  - `XH_OS_ThreadCreate` 正常，CMSIS-RTOS 允许启动前创建线程。
- **环形缓冲跨 ISR/线程**：单生产者/单消费者模型；多生产者需自行加临界区。

## 4. 内存

- 核心库不做动态分配：环形缓冲与链表内存全部由调用方提供。
- `XH_Base_StaticByteRing<N>` / `XH_Base_SpscRing<T,N>` 的内存内嵌在对象里，
  对象可以整体放进 CCM（见 `X-HiBer-CCM` 的 `docs/quickstart.md`）。
- CMSIS_V2 后端的线程与信号量走 RTOS 堆；`none` 后端走静态池。

## 5. 已知限制

| 限制 | 说明 |
| --- | --- |
| C23 枚举语法 | 需要 GCC 9+（`gnu23`，或在 `gnu11` 下作为扩展）。旧工具链请先升级 |
| CMSIS_V1 后端 | 直接调用 FreeRTOS 内核 API，不链接 `cmsis_os.c`；CMSIS 的毫秒封装语义由本库提供 |
| `stack_in_ccm` | 只有 `cmsis_v2` 后端且应用提供 `XH_OS_AllocThreadStack` 时生效 |
| 单核假设 | 屏障实现针对单核 Cortex-M；多核平台需替换 `XH_Dmb` |
| 无超时精度的软件定时器 | 本库不提供软件定时器，请用 RTOS 或硬件定时器 |

## 6. 移植到其他 CPU

`xh_def.h` 中三处平台相关实现集中在文件头部：

- `XH_Dmb()`：内存屏障（x86/主机用 `atomic_thread_fence`）；
- `XH_IrqSave()` / `XH_IrqRestore()`：中断屏蔽；
- `XH_Base_AssertFailed()` 中的停机实现。

非 ARM 平台会自动退化为 C11 原子栅栏与无操作中断屏蔽，可在主机上做单元测试。
