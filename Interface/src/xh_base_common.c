/**
 * @file    xh_base_common.c
 * @brief   X-HiBer-Base 核心：与 OS 后端无关的公共实现。
 */
#include "xh_def.h"
#include "xh_os.h"

#ifndef XH_BASE_VERSION_STRING_VALUE
#define XH_BASE_VERSION_STRING_VALUE "0.1.0"
#endif

const char *XH_Base_Version(void)
{
  return XH_BASE_VERSION_STRING_VALUE;
}

const char *XH_Base_StatusToString(XH_Status status)
{
  switch (status) {
    case XH_STATUS_PENDING:      return "PENDING";
    case XH_STATUS_OK:           return "OK";
    case XH_STATUS_FAILED:       return "FAILED";
    case XH_STATUS_INIT_ERR:     return "INIT_ERR";
    case XH_STATUS_ARG_ERR:      return "ARG_ERR";
    case XH_STATUS_STATE_ERR:    return "STATE_ERR";
    case XH_STATUS_SIZE_ERR:     return "SIZE_ERR";
    case XH_STATUS_CHECK_ERR:    return "CHECK_ERR";
    case XH_STATUS_NOT_SUPPORT:  return "NOT_SUPPORT";
    case XH_STATUS_NOT_FOUND:    return "NOT_FOUND";
    case XH_STATUS_NO_RESPONSE:  return "NO_RESPONSE";
    case XH_STATUS_NO_MEM:       return "NO_MEM";
    case XH_STATUS_NO_BUFF:      return "NO_BUFF";
    case XH_STATUS_TIMEOUT:      return "TIMEOUT";
    case XH_STATUS_EMPTY:        return "EMPTY";
    case XH_STATUS_FULL:         return "FULL";
    case XH_STATUS_BUSY:         return "BUSY";
    case XH_STATUS_PTR_NULL:     return "PTR_NULL";
    case XH_STATUS_OUT_OF_RANGE: return "OUT_OF_RANGE";
    default:                     return "UNKNOWN";
  }
}

/**
 * 默认断言失败处理：屏蔽中断后停机，便于调试器捕获调用栈。
 * 应用可提供同名强符号覆盖（例如串口打印后复位）。
 */
XH_WEAK void XH_Base_AssertFailed(const char *file, int line, const char *expr)
{
  (void)file;
  (void)line;
  (void)expr;
#if defined(__arm__) || defined(__ARM_ARCH) || defined(__ARM_ARCH_7M__)
  __asm__ volatile("cpsid i" ::: "memory");
#endif
  for (;;) {
    /* 等待调试器或看门狗复位 */
  }
}

/**
 * 默认线程栈供给钩子：返回 nullptr 表示交给 RTOS 自行分配。
 * CCM 库或应用可提供同名强符号，把线程栈放到 CCM。
 */
XH_WEAK void *XH_OS_v1_AllocThreadStack(uint32_t size)
{
  (void)size;
  return nullptr;
}
