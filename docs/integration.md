# 集成指南

面向把 X-HiBer-OS 集成进自有固件工程的 CMake 接入细节：目标结构、submodule 引入、全部缓存变量、四个后端的完整接入片段、以及混合 C/C++ 工程的链接规则。

## 1. 构建目标结构

本库定义三个 CMake 目标，业务只应接触聚合入口：

| 目标 | 别名 | 内容 | 链接关系 |
|---|---|---|---|
| `xhiber_os_interface` | `XH::os_interface` | `xh_base_common.c` / `xh_base_ring.c` / `xh_base_list.c`（状态码、环形缓冲、链表、OS 接口声明） | 无外部依赖；`PUBLIC` 导出 `Interface/include`（仅构建期）与 `XH_OS_VERSION_STRING_VALUE` 宏 |
| `xhiber_os_bsp` | `XH::os_bsp` | 按 `XH_OS_BACKEND` 选择的**单个**后端源文件 | `PUBLIC` 依赖 `xhiber_os_interface`；宿主存在 `stm32cubemx` 目标时 `PRIVATE` 链接之；libxr 后端另 `PUBLIC` 链接 `${XH_LIBXR_TARGET}` |
| `xhiber_os` | `XH::os` | `Interface/src/xh_os.cpp`（C++ 权威实现 + C 兼容层），**固定 STATIC** | `PUBLIC` 聚合 `xhiber_os_interface` 与 `xhiber_os_bsp` |

结构要点：

- 接口实现 `xh_os.cpp` 放在**聚合静态库**而不是 INTERFACE 目标里：静态库链接顺序是"依赖者在前、被依赖者靠后"，若放在 INTERFACE 目标，它会排在 `xhiber_os_bsp` 之前，导致 `XH_OS_BSP_*` 符号找不到定义。
- `XH_OS_LIB_TYPE` 只影响 `xhiber_os_interface` 与 `xhiber_os_bsp`；聚合库 `xhiber_os` 固定 STATIC，`STATIC` 链接 `OBJECT` 库时 CMake 自动带上其目标文件，无需手工处理。
- 头文件搜索路径由 `xhiber_os_interface` 以 `PUBLIC` / `$<BUILD_INTERFACE:...>` 导出——即只在构建树内可见，本库不设计为 install/导出型包，接入方式就是 `add_subdirectory`。

## 2. submodule 引入（标准流程）

```bash
git submodule add <本仓库地址> submodules/X-HiBer-OS
```

宿主 `CMakeLists.txt`：

```cmake
# 1) 先选后端（必须在 add_subdirectory 之前）
set(XH_OS_BACKEND "cmsis_v2" CACHE STRING "" FORCE)

# 2) 加入本库
add_subdirectory(submodules/X-HiBer-OS)

# 3) 业务目标只链接聚合入口
target_link_libraries(app PRIVATE xhiber_os)
```

`CACHE ... FORCE` 的原因：缓存变量在重复配置时保留旧值，`FORCE` 保证宿主工程每次都得到声明的后端。后端选错时配置期直接 `FATAL_ERROR`（非法值、libxr 路径缺失等），不会拖到编译期。

## 3. 缓存变量总表

| 变量 | 类型 | 默认 | 取值 / 校验规则 |
|---|---|---|---|
| `XH_OS_BACKEND` | STRING | `cmsis_v2` | `none` / `cmsis_v1` / `cmsis_v2` / `libxr`；非法值 `FATAL_ERROR` |
| `XH_OS_LIB_TYPE` | STRING | `STATIC` | `STATIC` / `OBJECT`；其余值 `FATAL_ERROR` |
| `XH_LIBXR_DIR` | PATH | 空 | `libxr` 后端必填；须含 `src/libxr.hpp` 且存在 `system/<XH_LIBXR_SYSTEM>`，两条都校验 |
| `XH_LIBXR_SYSTEM` | STRING | `freertos` | `freertos` / `linux` / `none` / `threadx` / `webasm` / `webots` |
| `XH_LIBXR_TARGET` | STRING | `xr` | LibXR 的 CMake 目标名；`add_subdirectory(X-HiBer-OS)` 时该目标必须已存在，否则 `FATAL_ERROR` |
| `XH_LIBXR_PLATFORM_INIT` | BOOL | `OFF` | `ON` → `XH_OS_v1_Init` 内部调用一次 `LibXR::PlatformInit()` |

各变量语义与运行时影响详见 [config.md](config.md)。

## 4. 各后端完整接入片段

### 4.1 cmsis_v2（默认）

宿主工程需提供 CMSIS-RTOS V2 包装（`cmsis_os2.c`）与 FreeRTOS，典型为 CubeMX 生成的 CMSIS_V2 工程。

```cmake
set(XH_OS_BACKEND "cmsis_v2" CACHE STRING "" FORCE)
add_subdirectory(submodules/X-HiBer-OS)
target_link_libraries(app PRIVATE xhiber_os)
```

若宿主存在名为 `stm32cubemx` 的目标（CubeMX CMake 工程惯例），后端自动 `PRIVATE` 链接它，继承内核头文件路径与编译宏；无需 `target_include_directories` 传递 FreeRTOS 路径给本库。

### 4.2 cmsis_v1

宿主只需链接 FreeRTOS 内核（`FreeRTOS.h` / `task.h` / `semphr.h` 可见）。后端直接调用 `xTaskCreate` / `xSemaphore*`，**不使用** `cmsis_os.c`（CMSIS_V2 工程里该文件没有对应实现，直连内核保证两类工程都不缺符号）。

```cmake
set(XH_OS_BACKEND "cmsis_v1" CACHE STRING "" FORCE)
add_subdirectory(submodules/X-HiBer-OS)
target_link_libraries(app PRIVATE xhiber_os)
```

### 4.3 none（裸机）

零依赖。`Init` 时必须通过 `XH_OS_Config::tick_fn` 提供毫秒时基（如 `HAL_GetTick`）；容量与退化语义见 [config.md](config.md) 第 5 节。

```cmake
set(XH_OS_BACKEND "none" CACHE STRING "" FORCE)
add_subdirectory(submodules/X-HiBer-OS)
target_link_libraries(app PRIVATE xhiber_os)
```

### 4.4 libxr（可选后端）

LibXR 是**纯可选依赖**：只有显式选 `libxr` 时构建才涉及它。两条硬性顺序：

1. LibXR 必须在**本库之前**以 `add_subdirectory` 加入（后端要链接它的目标）；
2. `XH_LIBXR_DIR` 指向 LibXR 源码根目录（含 `src/` 与 `system/<os>/`）。

```cmake
set(LIBXR_SYSTEM "freertos")            # LibXR 自身的系统层变量
add_subdirectory(third_party/libxr libxr)

set(XH_OS_BACKEND "libxr" CACHE STRING "" FORCE)
set(XH_LIBXR_DIR "${CMAKE_SOURCE_DIR}/third_party/libxr" CACHE PATH "" FORCE)
add_subdirectory(submodules/X-HiBer-OS)
target_link_libraries(app PRIVATE xhiber_os)
```

配套规则：

- LibXR 目标名不是 `xr` 时用 `XH_LIBXR_TARGET` 指定。
- `XH_OS_v1_Init` 是否代调 `LibXR::PlatformInit()` 由 `XH_LIBXR_PLATFORM_INIT`（默认 OFF）决定；应用自行调用更可控。
- 该后端把 `xhiber_os_bsp` 的 C++ 标准抬到 20（LibXR 要求）；宿主工具链需支持。
- 运行前提：`configTICK_RATE_HZ == 1000`，LibXR 与宿主 HAL 同一套 FreeRTOS。
- `stack_in_ccm` 在本后端不生效（LibXR `Thread::Create` 固定动态创建）；信号量 `max` 被忽略（LibXR 计数信号量无上限）。

## 5. 语言标准与编译选项

- 本库目标固定 **C23 / C++17**（`C_STANDARD_REQUIRED` / `CXX_STANDARD_REQUIRED` 为 ON），宿主工程不必为其设置标准；libxr 后端的 BSP 目标例外为 C++20。
- `POSITION_INDEPENDENT_CODE` 固定 OFF。
- GCC / Clang 下三个目标均编译 `-Wall -Wextra`。
- 工具链最低要求：CMake ≥ 3.20，且编译器支持上述标准。

## 6. 纯 C 工程与混合工程

- C 兼容层 `XH_OS_v1_*` 定义在 `Interface/src/xh_os.cpp`，这是一个 **C++ 翻译单元**。因此即使业务全部是 C，也必须链接聚合目标 `xhiber_os`，并且链接阶段需要 C++ 运行时支持（arm-none-eabi 工具链用 `arm-none-eabi-g++` 做最终链接，或在链接选项中补 `--std=c++` 相关库）。直接只链 `xhiber_os_interface` + `xhiber_os_bsp` 会得到 `XH_OS_v1_*` 未定义。
- C / C++ 混合工程无额外要求：`xh_os.h` 自带 `extern "C"` 保护，C++ 侧直接用权威接口 `XH::OS::v1::*`。
- 头文件包含建议：C 工程包含 `xh_base.h`（聚合 `xh_def.h` / `xh_os.h` / `xh_ring.h` / `xh_list.h`）；C++ 工程包含 `xh_base.hpp`（另含两个 C++ 视图模板）。

## 7. 与其余 X-HiBer 库的关系

`XH_Status`、环形缓冲、链表位于接口层 `xhiber_os_interface`，与 OS 无关，任何库都可单独依赖；OS 抽象（线程/信号量/互斥量/时间/临界区）经聚合入口 `xhiber_os` 使用。业务与其余库统一只链接 `xhiber_os`，切换后端时业务与其余库零改动。

## 8. 接入自检清单

逐项确认即可安全进入业务开发：

- [ ] `XH_OS_BACKEND` 在 `add_subdirectory` 之前以 `FORCE` 设定，CMake 输出出现 `X-HiBer-OS: backend = <所选后端>`。
- [ ] 业务目标只链接 `xhiber_os`（或别名 `XH::os`）。
- [ ] `XH_OS_v1_Init` / `System::Init` 在调度器启动前调用；none 后端传入了 `tick_fn`。
- [ ] ISR 内只出现 `SemPostFromISR` / 临界区 / 只读查询（规则表见 [api.md](api.md) 第 6 节）。
- [ ] 使用 CCM 栈时已实现 `XH_OS_v1_AllocThreadStack`，且同一时刻只有一个 `stack_in_ccm` 线程存活。
- [ ] libxr 后端：LibXR 先于本库加入构建，`configTICK_RATE_HZ == 1000`。

## 9. 相关文档

- 入门步骤：[quickstart.md](quickstart.md)
- API 参考：[api.md](api.md)
- 配置详解：[config.md](config.md)
- 新增后端：[porting.md](porting.md)
