# -----------------------------------------------------------------------------
# X-HiBer-Base
#
# 组件：
#   xhiber_base        核心（状态码 / 环形缓冲 / 链表），与 OS 无关
#   xhiber_base_os_*   OS 子系统后端，三选一（与 HAL 的多实现方式一致）
#   xhiber_base_os     指向当前选中后端的别名，业务/其余库统一链接它
#   xhiber_base_all    便捷聚合（核心 + 当前后端）
#
# 用法（子模块方式引入）：
#   set(XH_BASE_OS "cmsis_v2" CACHE STRING "" FORCE)
#   add_subdirectory(submodules/X-HiBer-Base)
#   target_link_libraries(app PRIVATE xhiber_base_all)
# -----------------------------------------------------------------------------
cmake_minimum_required(VERSION 3.20)

project(X-HiBer-Base VERSION 0.1.0 LANGUAGES C CXX)

# 库类型：STATIC（默认）或 OBJECT
set(XH_BASE_LIB_TYPE "STATIC" CACHE STRING "xhiber_base library type: STATIC or OBJECT")
set_property(CACHE XH_BASE_LIB_TYPE PROPERTY STRINGS STATIC OBJECT)

# OS 后端：none / cmsis_v1 / cmsis_v2
set(XH_BASE_OS "cmsis_v2" CACHE STRING "OS backend: none | cmsis_v1 | cmsis_v2")
set_property(CACHE XH_BASE_OS PROPERTY STRINGS none cmsis_v1 cmsis_v2)

set(XH_BASE_C_STANDARD 23)
set(XH_BASE_CXX_STANDARD 17)

# -----------------------------------------------------------------------------
# 核心库
# -----------------------------------------------------------------------------
add_library(xhiber_base ${XH_BASE_LIB_TYPE})
add_library(XH::base ALIAS xhiber_base)

target_sources(xhiber_base PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core/xh_base_common.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core/xh_base_ring.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core/xh_base_list.c
)

target_include_directories(xhiber_base PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

set_target_properties(xhiber_base PROPERTIES
    C_STANDARD ${XH_BASE_C_STANDARD}
    C_STANDARD_REQUIRED ON
    CXX_STANDARD ${XH_BASE_CXX_STANDARD}
    CXX_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE OFF
)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(xhiber_base PRIVATE -Wall -Wextra)
endif()

target_compile_definitions(xhiber_base PUBLIC
    XH_BASE_VERSION_STRING_VALUE="${PROJECT_VERSION}"
)

# -----------------------------------------------------------------------------
# OS 子系统：按 XH_BASE_OS 选择后端实现
# -----------------------------------------------------------------------------
set(XH_OS_BACKEND_SOURCE "")
set(XH_OS_BACKEND_TARGET "")

if(XH_BASE_OS STREQUAL "none")
    set(XH_OS_BACKEND_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/os/none/xh_os_none.c)
    set(XH_OS_BACKEND_TARGET xhiber_base_os_none)
elseif(XH_BASE_OS STREQUAL "cmsis_v1")
    set(XH_OS_BACKEND_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/os/cmsis_v1/xh_os_cmsis_v1.c)
    set(XH_OS_BACKEND_TARGET xhiber_base_os_cmsis_v1)
elseif(XH_BASE_OS STREQUAL "cmsis_v2")
    set(XH_OS_BACKEND_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/os/cmsis_v2/xh_os_cmsis_v2.c)
    set(XH_OS_BACKEND_TARGET xhiber_base_os_cmsis_v2)
else()
    message(FATAL_ERROR "X-HiBer-Base: unknown XH_BASE_OS='${XH_BASE_OS}' (none|cmsis_v1|cmsis_v2)")
endif()

message(STATUS "X-HiBer-Base: OS backend = ${XH_BASE_OS} (${XH_OS_BACKEND_TARGET})")

add_library(${XH_OS_BACKEND_TARGET} ${XH_BASE_LIB_TYPE}
    ${XH_OS_BACKEND_SOURCE}
)

target_link_libraries(${XH_OS_BACKEND_TARGET} PUBLIC xhiber_base)
# 若宿主工程提供 stm32cubemx 接口目标（STM32CubeMX 生成的工程），
# 自动继承其包含路径与编译宏（FreeRTOS / CMSIS / HAL 头文件）。
if(TARGET stm32cubemx)
    target_link_libraries(${XH_OS_BACKEND_TARGET} PRIVATE stm32cubemx)
endif()

set_target_properties(${XH_OS_BACKEND_TARGET} PROPERTIES
    C_STANDARD ${XH_BASE_C_STANDARD}
    C_STANDARD_REQUIRED ON
    CXX_STANDARD ${XH_BASE_CXX_STANDARD}
    CXX_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE OFF
)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${XH_OS_BACKEND_TARGET} PRIVATE -Wall -Wextra)
endif()

# 统一入口名：业务代码只认 xhiber_base_os
add_library(xhiber_base_os ALIAS ${XH_OS_BACKEND_TARGET})
add_library(XH::os ALIAS ${XH_OS_BACKEND_TARGET})

# 聚合：核心 + 当前后端
add_library(xhiber_base_all INTERFACE)
add_library(XH::base_all ALIAS xhiber_base_all)
target_link_libraries(xhiber_base_all INTERFACE xhiber_base ${XH_OS_BACKEND_TARGET})
