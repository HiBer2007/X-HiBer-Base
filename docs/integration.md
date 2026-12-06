# 集成方式

## 1. 作为 submodule 引入

```bash
git submodule add https://github.com/HiBer2007/X-HiBer-Base.git third_party/X-HiBer-Base
git commit -m "chore: add X-HiBer-Base submodule"
```

克隆带 submodule 的工程：

```bash
git clone --recursive <your-repo>
# 或已克隆后
git submodule update --init --recursive
```

## 2. CMake 集成

```cmake
add_subdirectory(third_party/X-HiBer-Base)

target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE xhiber_base_all)
```

也可只链接需要的部分：

| 目标 | 内容 |
| --- | --- |
| `xhiber_base` | 核心：状态码 / 环形缓冲 / 链表，不依赖任何 OS |
| `xhiber_base_os` | 当前选中的 OS 后端（`XH_BASE_OS`） |
| `xhiber_base_all` | 上面两者之和（推荐） |

别名：`XH::base`、`XH::os`、`XH::base_all`。

## 3. 选择 OS 后端

```cmake
set(XH_BASE_OS "none" CACHE STRING "" FORCE)       # 裸机
set(XH_BASE_OS "cmsis_v1" CACHE STRING "" FORCE)   # FreeRTOS 内核 + V1 语义
set(XH_BASE_OS "cmsis_v2" CACHE STRING "" FORCE)   # CMSIS-RTOS V2（默认）
```

具体目标是 `xhiber_base_os_<后端名>`（`_none` / `_cmsis_v1` / `_cmsis_v2`），
`xhiber_base_os` 是指向当前选中后端的别名，业务代码只认这个名字。

## 4. 库类型：静态库 / 对象库

```cmake
set(XH_BASE_LIB_TYPE "OBJECT" CACHE STRING "" FORCE)   # 默认 STATIC
```

- `STATIC`：常规静态库，链接即可。
- `OBJECT`：对象库，与 CubeMX 生成的 `STM32_Drivers` / `FreeRTOS` 风格一致，`--gc-sections` 逐对象生效。

两种方式对使用方代码零差别，都是 `target_link_libraries(app PRIVATE xhiber_base_all)`。

## 5. 工具链要求

| 项目 | 要求 |
| --- | --- |
| C 标准 | C23（`-std=gnu23`）。GCC 9+ 也可在 `gnu11` 下用固定底层类型枚举扩展 |
| C++ 标准 | C++17 |
| 编译器 | arm-none-eabi-gcc 10+（GCC 15.3.1 验证） |
| C++ 选项 | 建议 `-fno-exceptions -fno-rtti -fno-threadsafe-statics`（本库不使用这些特性） |

## 6. CubeMX 工程注意事项

- 本库不修改 CubeMX 生成的任何文件，只在你的 `CMakeLists.txt` 中 `add_subdirectory`。
- `USER CODE` 区之外的文件不会被重新生成覆盖。
- 若工程原本只 `enable_language(C ASM)`，需补上 CXX：
  ```cmake
  enable_language(CXX)
  set(CMAKE_CXX_STANDARD 17)
  ```
