/**
 * @file    xh_def.h
 * @brief   X-HiBer 公共定义：状态码、编译器抽象、屏障、断言。
 * @note    C23（gnu23）与 C++17 双语言可用。
 *
 * 命名约定：
 *   仓库/组件  X-HiBer-<NAME>
 *   程序元素   XH_<NAME>_<what>       例如 XH_Base_StatusToString
 *              XH_<NAME>_Class        例如 XH_CAN_Channel
 *
 * 本文件刻意只保留"无法用枚举/函数表达"的宏：
 *   - 编译器属性（XH_PACKED / XH_ALIGNAS / XH_SECTION / XH_WEAK ...）
 *   - 断言（需要 __FILE__ / __LINE__ / #expr）
 *   - 纯编译期表达式工具（XH_ARRAY_SIZE / XH_MIN / XH_MAX / XH_CLAMP）
 * 其余一律用枚举类型或 static inline 函数。
 */
#ifndef XH_DEF_H
#define XH_DEF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
#include <atomic>
#else
#include <stdatomic.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------- */
/* 版本                                                                      */
/* ------------------------------------------------------------------------- */
/* 版本号是编译期常量，用枚举表达（C23 固定底层类型）。 */
typedef enum XH_Base_VersionConst : uint32_t {
  XH_BASE_VERSION_MAJOR = 0,
  XH_BASE_VERSION_MINOR = 1,
  XH_BASE_VERSION_PATCH = 0
} XH_Base_VersionConst;

/** @brief 版本字符串，形如 "0.1.0"。 */
const char *XH_Base_Version(void);

/* ------------------------------------------------------------------------- */
/* 状态码                                                                    */
/* ------------------------------------------------------------------------- */
/**
 * @brief 统一操作结果。
 *
 * 约定（与 LibXR ErrorCode 数值语义一致，便于互译）：
 *   正值  非终态（进行中）
 *   0     成功
 *   负值  失败原因
 *
 * 固定底层类型 int32_t：跨文件 ABI 稳定，也可安全用于 packed 结构。
 */
typedef enum XH_Status : int32_t {
  XH_STATUS_PENDING = 1,       /**< 操作进行中 */
  XH_STATUS_OK = 0,            /**< 成功 */
  XH_STATUS_FAILED = -1,       /**< 未分类失败 */
  XH_STATUS_INIT_ERR = -2,     /**< 初始化错误 */
  XH_STATUS_ARG_ERR = -3,      /**< 参数错误 */
  XH_STATUS_STATE_ERR = -4,    /**< 状态错误 */
  XH_STATUS_SIZE_ERR = -5,     /**< 尺寸不符 */
  XH_STATUS_CHECK_ERR = -6,    /**< 校验失败 */
  XH_STATUS_NOT_SUPPORT = -7,  /**< 不支持该功能 */
  XH_STATUS_NOT_FOUND = -8,    /**< 对象不存在 */
  XH_STATUS_NO_RESPONSE = -9,  /**< 无响应 */
  XH_STATUS_NO_MEM = -10,      /**< 内存不足 */
  XH_STATUS_NO_BUFF = -11,     /**< 缓冲不足 */
  XH_STATUS_TIMEOUT = -12,     /**< 超时 */
  XH_STATUS_EMPTY = -13,       /**< 数据为空 */
  XH_STATUS_FULL = -14,        /**< 已满 */
  XH_STATUS_BUSY = -15,        /**< 忙 */
  XH_STATUS_PTR_NULL = -16,    /**< 空指针 */
  XH_STATUS_OUT_OF_RANGE = -17 /**< 越界 */
} XH_Status;

/** @brief 状态码转常量字符串（不分配内存，可安全用于 ISR/日志）。 */
const char *XH_Base_StatusToString(XH_Status status);

/** @brief 状态码是否为成功（0）。 */
static inline bool XH_Base_StatusIsOk(XH_Status status)
{
  return status == XH_STATUS_OK;
}

/** @brief 状态码是否为失败（负值）。 */
static inline bool XH_Base_StatusIsError(XH_Status status)
{
  return (int32_t)status < 0;
}

/* ------------------------------------------------------------------------- */
/* 通用编译期工具（inline 函数，避免宏）                                     */
/* ------------------------------------------------------------------------- */
/*
 * 语言差异适配：C23 没有 constexpr 函数，C++ 有。
 * C++ 下展开为 constexpr（可用于 static_assert / 模板参数），C 下为 static inline。
 */
#ifdef __cplusplus
#define XH_INLINE_FN constexpr
#else
#define XH_INLINE_FN static inline
#endif

/** @brief 是否为 2 的幂。 */
XH_INLINE_FN bool XH_IsPow2(uint32_t value)
{
  return (value != 0u) && ((value & (value - 1u)) == 0u);
}

/** @brief 低位掩码：bits = 4 → 0x0F。bits >= 32 时返回全 1。 */
XH_INLINE_FN uint32_t XH_MaskU32(uint32_t bits)
{
  return (bits >= 32u) ? 0xFFFFFFFFu : ((1u << bits) - 1u);
}

/** @brief 向上取整到 2 的幂；0 → 1。 */
XH_INLINE_FN uint32_t XH_Pow2Ceil(uint32_t value)
{
  if (value <= 1u) {
    return 1u;
  }
  --value;
  value |= value >> 1;
  value |= value >> 2;
  value |= value >> 4;
  value |= value >> 8;
  value |= value >> 16;
  return value + 1u;
}

/* ------------------------------------------------------------------------- */
/* 编译器属性（只能用宏）                                                    */
/* ------------------------------------------------------------------------- */
#if defined(__GNUC__) || defined(__clang__)
#define XH_PACKED __attribute__((packed))
#define XH_ALIGNAS(n) __attribute__((aligned(n)))
#define XH_NOINLINE __attribute__((noinline))
#define XH_ALWAYS_INLINE inline __attribute__((always_inline))
#define XH_WEAK __attribute__((weak))
#define XH_USED __attribute__((used))
#define XH_SECTION(name) __attribute__((section(name)))
#define XH_LIKELY(x) (__builtin_expect(!!(x), 1))
#define XH_UNLIKELY(x) (__builtin_expect(!!(x), 0))
#else
#define XH_PACKED
#define XH_ALIGNAS(n)
#define XH_NOINLINE
#define XH_ALWAYS_INLINE inline
#define XH_WEAK
#define XH_USED
#define XH_SECTION(name)
#define XH_LIKELY(x) (x)
#define XH_UNLIKELY(x) (x)
#endif

/* 纯编译期数组长度与数值工具：语言没有可替代的枚举/函数形式。 */
#define XH_ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define XH_MIN(a, b) (((a) < (b)) ? (a) : (b))
#define XH_MAX(a, b) (((a) > (b)) ? (a) : (b))
#define XH_CLAMP(v, lo, hi) (((v) < (lo)) ? (lo) : (((v) > (hi)) ? (hi) : (v)))

/* ------------------------------------------------------------------------- */
/* 内存屏障与中断屏蔽（inline 函数）                                         */
/* ------------------------------------------------------------------------- */
/** @brief 编译器屏障：阻止编译器跨越重排访存。 */
static inline void XH_CompilerBarrier(void)
{
#if defined(__GNUC__) || defined(__clang__)
  __asm__ volatile("" ::: "memory");
#else
  /* 其他编译器退化为空操作 */
#endif
}

/**
 * @brief 数据内存屏障（单核 Cortex-M 上跨 ISR/线程发布索引时使用）。
 * @note  ARMv7-M 上生成单条 DMB，约 1~2 周期；每批操作一次即可。
 */
static inline void XH_Dmb(void)
{
#if defined(__arm__) || defined(__ARM_ARCH) || defined(__ARM_ARCH_7M__)
  __asm__ volatile("dmb sy" ::: "memory");
#else
#ifdef __cplusplus
  std::atomic_thread_fence(std::memory_order_seq_cst);
#else
  atomic_thread_fence(memory_order_seq_cst);
#endif
#endif
}

/**
 * @brief 进入临界区：保存并屏蔽中断。
 * @return 令牌，必须原样传给 XH_IrqRestore。
 */
static inline uint32_t XH_IrqSave(void)
{
#if defined(__arm__) || defined(__ARM_ARCH) || defined(__ARM_ARCH_7M__)
  uint32_t primask;
  __asm__ volatile("mrs %0, primask\n\tcpsid i" : "=r"(primask):: "memory");
  return primask;
#else
  return 0u;
#endif
}

/** @brief 恢复临界区前保存的中断状态。 */
static inline void XH_IrqRestore(uint32_t token)
{
#if defined(__arm__) || defined(__ARM_ARCH) || defined(__ARM_ARCH_7M__)
  __asm__ volatile("msr primask, %0" ::"r"(token) : "memory");
#else
  (void)token;
#endif
}

/* ------------------------------------------------------------------------- */
/* 断言                                                                      */
/* ------------------------------------------------------------------------- */
/**
 * XH_ASSERT   仅调试构建有效（XH_ASSERT_ENABLE=1），发布版本零开销。
 * XH_REQUIRE  默认始终有效，用于"出错必须立刻发现"的契约检查；
 *             可用 XH_REQUIRE_ENABLE=0 在极端性能场景关闭。
 *
 * 这两组是仅有保留的"逻辑宏"：它们需要 __FILE__ / __LINE__ / 字符串化表达式，
 * 用函数或枚举无法表达。
 */
#ifndef XH_ASSERT_ENABLE
#if defined(DEBUG) || defined(XH_DEBUG)
#define XH_ASSERT_ENABLE 1
#else
#define XH_ASSERT_ENABLE 0
#endif
#endif

#ifndef XH_REQUIRE_ENABLE
#define XH_REQUIRE_ENABLE 1
#endif

/** @brief 断言失败处理（弱符号，应用可覆盖以实现断点/复位/日志）。 */
void XH_Base_AssertFailed(const char *file, int line, const char *expr);

#if XH_ASSERT_ENABLE
#define XH_ASSERT(expr)                                                    \
  do {                                                                     \
    if (XH_UNLIKELY(!(expr))) {                                            \
      XH_Base_AssertFailed(__FILE__, __LINE__, #expr);                     \
    }                                                                      \
  } while (0)
#else
#define XH_ASSERT(expr) ((void)0)
#endif

#if XH_REQUIRE_ENABLE
#define XH_REQUIRE(expr)                                                   \
  do {                                                                     \
    if (XH_UNLIKELY(!(expr))) {                                            \
      XH_Base_AssertFailed(__FILE__, __LINE__, #expr);                     \
    }                                                                      \
  } while (0)
#else
#define XH_REQUIRE(expr) ((void)0)
#endif

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XH_DEF_H */
