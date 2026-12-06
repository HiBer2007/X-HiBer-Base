# X-HiBer-Base

X-HiBer 系列嵌入式通讯/内存库的公共底座：**状态码、无锁环形缓冲、侵入式链表、OS 抽象子系统**。

面向 STM32（Cortex-M4/M7）这类资源受限平台，也可在任意 C23 / C++17 工程中使用。

## 特性

- **OS 子系统可替换**：同一套 `xh_os.h` 接口，链接 `xhiber_base_os_cmsis_v2` / `xhiber_base_os_cmsis_v1` / `xhiber_base_os_none` 三者之一即可，业务代码零改动（与 STM32 HAL 的多实现方式一致）。
- **无锁 SPSC 环形缓冲**：索引回绕用掩码，生产/消费各占一端；提供零拷贝连续区间指针，直接对接 DMA。
- **侵入式链表**：节点内嵌在业务对象里，增删 O(1)，零内存分配。
- **少宏、强类型**：状态码/优先级/风格都是带固定底层类型的枚举（C23 `enum E : int32_t`，C++ 同语法），仅保留编译器属性与断言这类无法替代的宏。
- **C ABI**：核心接口全部是 C 函数，C 工程可直接调用；C++ 工程额外获得类型安全的模板视图。
- 无虚函数、无异常、无 RTTI、不做动态内存分配。

## 快速开始

```cmake
# CMakeLists.txt
set(XH_BASE_OS "cmsis_v2" CACHE STRING "" FORCE)   # none | cmsis_v1 | cmsis_v2
add_subdirectory(submodules/X-HiBer-Base)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE xhiber_base_all)
```

```c
#include "xh_base.h"

static uint8_t s_rx_mem[256];
static XH_Base_ByteRing s_rx;

void App_Init(void)
{
  XH_OS_Config os_cfg = { .tick_fn = HAL_GetTick };
  XH_OS_Init(&os_cfg);
  XH_Base_ByteRingInit(&s_rx, s_rx_mem, sizeof(s_rx_mem));
}

/* ISR 里收字节 */
void App_RxIsr(const uint8_t *data, uint32_t len)
{
  XH_Base_ByteRingWrite(&s_rx, data, len);
}
```

C++ 侧：

```cpp
#include "xh_base.hpp"

XH_Base_StaticByteRing<512> rx_ring;   // 缓冲内嵌，可整体放进 CCM
```

## 文档

| 文档 | 内容 |
| --- | --- |
| [docs/quickstart.md](docs/quickstart.md) | 5 分钟接入，三种 OS 环境的最小示例 |
| [docs/integration.md](docs/integration.md) | submodule / CMake 集成，库类型与后端选择 |
| [docs/api.md](docs/api.md) | 状态码、环形缓冲、链表、OS 接口速查 |
| [docs/config.md](docs/config.md) | 编译选项、内存与中断约束、已知限制 |
| [docs/porting.md](docs/porting.md) | 新增 OS 后端（例如 Zephyr / RT-Thread）的步骤 |

## 版本

当前 `0.1.0`。接口在 `0.x` 期间可能微调，`1.0.0` 起保证 ABI 稳定。

## 许可

MIT，见 [LICENSE](LICENSE)。
