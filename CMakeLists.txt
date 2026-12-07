# -----------------------------------------------------------------------------
# X-HiBer-OS
#
# 模块（只建当前真正需要的，未用到的模块名不预留）：
#   xhiber_os_interface  对外接口层：状态码 / 无锁环形缓冲 / 侵入式链表 / OS 接口声明
#   xhiber_os_bsp        后端实现：按 XH_OS_BACKEND 选择 cmsis_v2 / cmsis_v1 / none
#   xhiber_os            聚合入口（INTERFACE），业务与其余库统一链接它
#
# 用法（submodule 方式引入）：
#   set(XH_OS_BACKEND "cmsis_v2" CACHE STRING "" FORCE)
#   add_subdirectory(submodules/X-HiBer-OS)
#   target_link_libraries(app PRIVATE xhiber_os)
# -----------------------------------------------------------------------------
cmake_minimum_required(VERSION 3.20)

project(X-HiBer-OS VERSION 0.1.0 LANGUAGES C CXX)

# 库类型：STATIC（默认）或 OBJECT
set(XH_OS_LIB_TYPE "STATIC" CACHE STRING "X-HiBer-OS library type: STATIC or OBJECT")
set_property(CACHE XH_OS_LIB_TYPE PROPERTY STRINGS STATIC OBJECT)

# OS 后端：none / cmsis_v1 / cmsis_v2（libxr 后续补充）
set(XH_OS_BACKEND "cmsis_v2" CACHE STRING "OS backend: none | cmsis_v1 | cmsis_v2")
set_property(CACHE XH_OS_BACKEND PROPERTY STRINGS none cmsis_v1 cmsis_v2)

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
else()
    message(FATAL_ERROR "X-HiBer-OS: unknown XH_OS_BACKEND='${XH_OS_BACKEND}' (none|cmsis_v1|cmsis_v2)")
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
# 聚合入口：业务与其余库只认 xhiber_os
# -----------------------------------------------------------------------------
# 接口实现（C++ 类 + C 兼容层）放在聚合库里：
# 静态库链接顺序是"依赖者在前、被依赖者靠后"，把实现放在 INTERFACE 目标里
# 会让它排在 xhiber_os_bsp 之前，导致 XH_OS_BSP_* 找不到定义。
add_library(xhiber_os ${XH_OS_LIB_TYPE} ${CMAKE_CURRENT_SOURCE_DIR}/Interface/src/xh_os.cpp)
add_library(XH::os ALIAS xhiber_os)
target_link_libraries(xhiber_os PUBLIC xhiber_os_interface xhiber_os_bsp)

# OBJECT 库没有链接步骤，依赖者的目标文件不会自动带过来；
# 显式把两个模块的目标文件塞进聚合库，保证 OBJECT 模式下也能解析 XH_OS_BSP_*。
if(XH_OS_LIB_TYPE STREQUAL "OBJECT")
    target_sources(xhiber_os PRIVATE
        $<TARGET_OBJECTS:xhiber_os_interface>
        $<TARGET_OBJECTS:xhiber_os_bsp>
    )
endif()
set_target_properties(xhiber_os PROPERTIES ${XH_OS_COMMON_PROPS})
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(xhiber_os PRIVATE -Wall -Wextra)
endif()
