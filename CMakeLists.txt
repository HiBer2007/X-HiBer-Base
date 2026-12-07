# -----------------------------------------------------------------------------
# X-HiBer-OS
#
# 模块（只建当前真正需要的，未用到的模块名不预留）：
#   xhiber_os_interface  对外接口层：状态码 / 无锁环形缓冲 / 侵入式链表 / OS 接口声明
#   xhiber_os_bsp        后端实现：按 XH_OS_BACKEND 选择 cmsis_v2 / cmsis_v1 / none / libxr
#   xhiber_os            聚合入口（STATIC），业务与其余库统一链接它
#
# 依赖说明：
#   - cmsis_v1 / cmsis_v2 依赖宿主工程提供的 CMSIS-RTOS 与 FreeRTOS；
#   - none 无任何依赖；
#   - libxr 是**可选后端**：只有显式 -DXH_OS_BACKEND=libxr 时才需要 LibXR，
#     默认构建与其余后端完全不涉及 LibXR，其余五个库也不会依赖它。
#
# 用法（submodule 方式引入）：
#   set(XH_OS_BACKEND "cmsis_v2" CACHE STRING "" FORCE)
#   add_subdirectory(submodules/X-HiBer-OS)
#   target_link_libraries(app PRIVATE xhiber_os)
#
#   可选 LibXR 后端（LibXR 必须在 add_subdirectory 之前加进来）：
#   set(LIBXR_SYSTEM "freertos")
#   add_subdirectory(<path>/libxr libxr)
#   set(XH_OS_BACKEND "libxr" CACHE STRING "" FORCE)
#   set(XH_LIBXR_DIR "<path>/libxr" CACHE PATH "" FORCE)
#   add_subdirectory(submodules/X-HiBer-OS)
# -----------------------------------------------------------------------------
cmake_minimum_required(VERSION 3.20)

project(X-HiBer-OS VERSION 0.1.0 LANGUAGES C CXX)

# 库类型：STATIC（默认）或 OBJECT
set(XH_OS_LIB_TYPE "STATIC" CACHE STRING "X-HiBer-OS library type: STATIC or OBJECT")
set_property(CACHE XH_OS_LIB_TYPE PROPERTY STRINGS STATIC OBJECT)

# OS 后端：none / cmsis_v1 / cmsis_v2 / libxr
set(XH_OS_BACKEND "cmsis_v2" CACHE STRING "OS backend: none | cmsis_v1 | cmsis_v2 | libxr")
set_property(CACHE XH_OS_BACKEND PROPERTY STRINGS none cmsis_v1 cmsis_v2 libxr)

# libxr 后端需要知道 LibXR 源码根目录（其含 src/ 与 system/<os>/）。
set(XH_LIBXR_DIR "" CACHE PATH "LibXR source root (required when XH_OS_BACKEND=libxr)")
# LibXR 的系统适配层目录名：freertos / linux / none / threadx / webasm / webots
set(XH_LIBXR_SYSTEM "freertos" CACHE STRING "LibXR system layer (system/<name>)")
# LibXR 的 CMake 目标名；宿主工程把 LibXR 用 add_subdirectory 加进来即可
set(XH_LIBXR_TARGET "xr" CACHE STRING "LibXR CMake target to link against")
# 是否由本库调用 LibXR::PlatformInit()（默认否：应用自己初始化更可控）
set(XH_LIBXR_PLATFORM_INIT OFF CACHE BOOL "Call LibXR::PlatformInit() from XH_OS_v1_Init")

set(XH_OS_C_STANDARD 23)
set(XH_OS_CXX_STANDARD 17)

if(NOT XH_OS_LIB_TYPE MATCHES "^(STATIC|OBJECT)$")
    message(FATAL_ERROR "X-HiBer-OS: XH_OS_LIB_TYPE must be STATIC or OBJECT")
endif()

set(XH_OS_COMMON_PROPS
    C_STANDARD ${XH_OS_C_STANDARD}
    C_STANDARD_REQUIRED ON
    CXX_STANDARD ${XH_OS_CXX_STANDARD}
    CXX_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE OFF
)

# -----------------------------------------------------------------------------
# Interface：与 OS 无关的核心
# -----------------------------------------------------------------------------
add_library(xhiber_os_interface ${XH_OS_LIB_TYPE})
add_library(XH::os_interface ALIAS xhiber_os_interface)

target_sources(xhiber_os_interface PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Interface/src/xh_base_common.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Interface/src/xh_base_ring.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Interface/src/xh_base_list.c
)

target_include_directories(xhiber_os_interface PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/Interface/include>
)

set_target_properties(xhiber_os_interface PROPERTIES ${XH_OS_COMMON_PROPS})
target_compile_definitions(xhiber_os_interface PUBLIC
    XH_OS_VERSION_STRING_VALUE="${PROJECT_VERSION}"
)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(xhiber_os_interface PRIVATE -Wall -Wextra)
endif()

# -----------------------------------------------------------------------------
# BSP：按 XH_OS_BACKEND 选择后端实现
# -----------------------------------------------------------------------------
set(XH_OS_BSP_SOURCE "")
if(XH_OS_BACKEND STREQUAL "none")
    set(XH_OS_BSP_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/BSP/src/none/xh_os_none.c)
elseif(XH_OS_BACKEND STREQUAL "cmsis_v1")
    set(XH_OS_BSP_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/BSP/src/cmsis_v1/xh_os_cmsis_v1.c)
elseif(XH_OS_BACKEND STREQUAL "cmsis_v2")
    set(XH_OS_BSP_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/BSP/src/cmsis_v2/xh_os_cmsis_v2.c)
elseif(XH_OS_BACKEND STREQUAL "libxr")
    # LibXR 是**可选依赖**：只有显式选了这个后端才需要它，其余后端与其余库完全不受影响。
    set(XH_OS_BSP_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/BSP/src/libxr/xh_os_libxr.cpp)
    set(XH_OS_NEED_LIBXR ON)

    if(NOT XH_LIBXR_DIR)
        message(FATAL_ERROR
            "X-HiBer-OS: XH_OS_BACKEND=libxr requires -DXH_LIBXR_DIR=<LibXR 源码根目录>。\n"
            "  LibXR 是可选依赖：不选这个后端时无需任何 LibXR 文件。\n"
            "  例：-DXH_OS_BACKEND=libxr -DXH_LIBXR_DIR=<path>/libxr")
    endif()
    if(NOT EXISTS "${XH_LIBXR_DIR}/src/libxr.hpp")
        message(FATAL_ERROR
            "X-HiBer-OS: XH_LIBXR_DIR='${XH_LIBXR_DIR}' 不像是 LibXR 源码根目录"
            "（找不到 src/libxr.hpp）")
    endif()
    if(NOT EXISTS "${XH_LIBXR_DIR}/system/${XH_LIBXR_SYSTEM}")
        message(FATAL_ERROR
            "X-HiBer-OS: LibXR 里没有 system/${XH_LIBXR_SYSTEM}，请用 -DXH_LIBXR_SYSTEM= 指定")
    endif()
else()
    message(FATAL_ERROR "X-HiBer-OS: unknown XH_OS_BACKEND='${XH_OS_BACKEND}' (none|cmsis_v1|cmsis_v2|libxr)")
endif()

message(STATUS "X-HiBer-OS: backend = ${XH_OS_BACKEND}")

add_library(xhiber_os_bsp ${XH_OS_LIB_TYPE} ${XH_OS_BSP_SOURCE})
add_library(XH::os_bsp ALIAS xhiber_os_bsp)

target_link_libraries(xhiber_os_bsp PUBLIC xhiber_os_interface)
# 宿主工程提供 stm32cubemx 接口目标时，自动继承其包含路径与编译宏
if(TARGET stm32cubemx)
    target_link_libraries(xhiber_os_bsp PRIVATE stm32cubemx)
endif()

set_target_properties(xhiber_os_bsp PROPERTIES ${XH_OS_COMMON_PROPS})
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(xhiber_os_bsp PRIVATE -Wall -Wextra)
endif()

# -----------------------------------------------------------------------------
# 可选后端：LibXR（只有选了 libxr 才会走到这里，其余情况零影响）
# -----------------------------------------------------------------------------
if(XH_OS_NEED_LIBXR)
    # LibXR 要求 C++20；只对这一个后端抬高标准
    set_target_properties(xhiber_os_bsp PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
    )

    if(NOT TARGET ${XH_LIBXR_TARGET})
        message(FATAL_ERROR
            "X-HiBer-OS: 找不到 CMake 目标 '${XH_LIBXR_TARGET}'。\n"
            "  请在 add_subdirectory(X-HiBer-OS) **之前**把 LibXR 加进来，例如：\n"
            "    set(LIBXR_SYSTEM \"${XH_LIBXR_SYSTEM}\")\n"
            "    add_subdirectory(${XH_LIBXR_DIR} libxr)\n"
            "  或用 -DXH_LIBXR_TARGET=<目标名> 指定。")
    endif()

    # 包含路径与编译宏由 LibXR 目标 PUBLIC 导出，这里只需要建立依赖关系
    target_link_libraries(xhiber_os_bsp PUBLIC ${XH_LIBXR_TARGET})

    if(XH_LIBXR_PLATFORM_INIT)
        target_compile_definitions(xhiber_os_bsp PRIVATE XH_OS_LIBXR_CALL_PLATFORM_INIT=1)
    endif()

    message(STATUS "X-HiBer-OS: libxr = ${XH_LIBXR_DIR} (system=${XH_LIBXR_SYSTEM}, target=${XH_LIBXR_TARGET})")
endif()

# -----------------------------------------------------------------------------
# 聚合入口：业务与其余库只认 xhiber_os
# -----------------------------------------------------------------------------
# 接口实现（C++ 类 + C 兼容层）放在聚合库里：
# 静态库链接顺序是"依赖者在前、被依赖者靠后"，把实现放在 INTERFACE 目标里
# 会让它排在 xhiber_os_bsp 之前，导致 XH_OS_BSP_* 找不到定义。
add_library(xhiber_os STATIC ${CMAKE_CURRENT_SOURCE_DIR}/Interface/src/xh_os.cpp)
add_library(XH::os ALIAS xhiber_os)
target_link_libraries(xhiber_os PUBLIC xhiber_os_interface xhiber_os_bsp)

# 聚合库固定用 STATIC：它只负责把 Interface/BSP 的目标文件与自身实现聚合起来，
# STATIC 链接 OBJECT 库时 CMake 会自动带上其目标文件，无需手工处理。
set_target_properties(xhiber_os PROPERTIES ${XH_OS_COMMON_PROPS})
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(xhiber_os PRIVATE -Wall -Wextra)
endif()
