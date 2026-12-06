# 新增 OS 后端

OS 子系统是可插拔的：新增后端 = 新增一个目录 + 一个 CMake 分支，接口头 `xh_os.h` 不变。

## 1. 需要实现的符号

| 符号 | 说明 |
| --- | --- |
| `XH_OS_GetStyle` | 返回本后端的 `XH_OS_Style` 枚举值 |
| `XH_OS_Init` | 保存配置（如 tick 回调），可重复调用 |
| `XH_OS_IsRunning` | 调度器是否已启动 |
| `XH_OS_TickGet` / `XH_OS_Delay` / `XH_OS_Yield` | 时间 |
| `XH_OS_CriticalEnter` / `XH_OS_CriticalExit` | 临界区 |
| `XH_OS_ThreadCreate` / `XH_OS_ThreadTerminate` / `XH_OS_ThreadSelf` | 线程 |
| `XH_OS_SemCreate` / `SemWait` / `SemPost` / `SemPostFromISR` / `SemGetCount` / `SemDelete` | 计数信号量 |
| `XH_OS_MutexCreate` / `Lock` / `Unlock` / `Delete` | 互斥量 |

`XH_OS_AllocThreadStack` 已有弱符号默认实现，无需重复定义。

## 2. 目录与 CMake

```
src/os/<backend>/xh_os_<backend>.c
```

在 `CMakeLists.txt` 的后端选择块中加一个分支：

```cmake
elseif(XH_BASE_OS STREQUAL "zephyr")
    set(XH_OS_BACKEND_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/os/zephyr/xh_os_zephyr.c)
    set(XH_OS_BACKEND_TARGET xhiber_base_os_zephyr)
```

`XH_OS_Style` 枚举需要同步增加一个成员（`xh_os.h`）。

## 3. 参考实现

- `src/os/none/xh_os_none.c` —— 最短的实现（约 250 行），静态池 + 非阻塞语义；
- `src/os/cmsis_v2/xh_os_cmsis_v2.c` —— 薄封装一个既有 RTOS API；
- `src/os/cmsis_v1/xh_os_cmsis_v1.c` —— 直接落内核 API，含优先级线性映射。

## 4. 优先级映射约定

`XH_OS_Priority` 取值 1（IDLE）… 48（REALTIME），数值与 CMSIS-RTOS 一致。

- 后端优先级数量足够（如 CMSIS-RTOS V2 的 56 级）时可直接透传；
- 数量不足（如 FreeRTOS `configMAX_PRIORITIES` 任意值）时，按下式线性映射：

```
native = (priority - 1) * (native_max - 1) / 47
```

保证"低于 / 等于 / 高于"的相对关系在任何配置下成立。

## 5. 自检清单

- [ ] `XH_OS_GetStyle` 返回值与 `XH_BASE_OS` 一致
- [ ] 调度器启动前后（`XH_OS_IsRunning` 为 false / true）都不崩溃
- [ ] ISR 内 `XH_OS_SemPostFromISR` 能唤醒等待线程
- [ ] `XH_OS_WAIT_FOREVER` 不会被当成 0 超时
- [ ] 临界区入口/出口成对，可在 ISR 内重入
- [ ] 三种编译优化等级（`-O0`/`-O2`/`-Os`）下行为一致
