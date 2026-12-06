/**
 * @file    xh_ring.h
 * @brief   单生产者/单消费者（SPSC）无锁环形缓冲（C ABI）。
 *
 * 特性：
 *   - 容量为 2 的幂，索引回绕用掩码完成，无除法；
 *   - 生产者（线程或 ISR）只写 head，消费者只写 tail，两侧无需加锁；
 *   - 提供"连续可写/可读区间"零拷贝指针，便于 DMA 与集中拷贝；
 *   - 索引发布点插入 DMB，保证数据先于索引可见。
 *
 * 限制（编译期保证不出来的，靠使用纪律）：
 *   - 一进一出。多个生产者需外层互斥（例如 XH_OS_CriticalEnter）。
 *   - 不持有缓冲内存，由调用方提供（可来自 CCM）。
 */
#ifndef XH_RING_H
#define XH_RING_H

#include "xh_def.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct XH_Base_ByteRing {
  uint8_t *buf;           /**< 调用方提供的内存 */
  uint32_t mask;          /**< capacity - 1 */
  volatile uint32_t head; /**< 生产者写 */
  volatile uint32_t tail; /**< 消费者写 */
} XH_Base_ByteRing;

/**
 * @brief 初始化。
 * @param mem 缓冲内存
 * @param cap 期望容量（字节）；向下取整到 2 的幂，最小 2
 * @return XH_STATUS_OK / ARG_ERR
 */
XH_Status XH_Base_ByteRingInit(XH_Base_ByteRing *r, void *mem, uint32_t cap);

/** @brief 实际容量（2 的幂）。 */
uint32_t XH_Base_ByteRingCapacity(const XH_Base_ByteRing *r);

/** @brief 当前可读字节数。 */
uint32_t XH_Base_ByteRingSize(const XH_Base_ByteRing *r);

/** @brief 当前可写字节数。 */
uint32_t XH_Base_ByteRingFree(const XH_Base_ByteRing *r);

bool XH_Base_ByteRingIsEmpty(const XH_Base_ByteRing *r);
bool XH_Base_ByteRingIsFull(const XH_Base_ByteRing *r);

/**
 * @brief 取得当前连续可写区间（不跨越回绕点）。
 * @param contig 输出连续字节数
 * @return 写指针；空间为 0 时返回 NULL
 */
uint8_t *XH_Base_ByteRingWritePtr(XH_Base_ByteRing *r, uint32_t *contig);

/** @brief 提交已写入 WritePtr 的 n 字节。 */
void XH_Base_ByteRingCommitWrite(XH_Base_ByteRing *r, uint32_t n);

/**
 * @brief 取得当前连续可读区间（不跨越回绕点）。
 * @param contig 输出连续字节数
 * @return 读指针；数据为 0 时返回 NULL
 */
const uint8_t *XH_Base_ByteRingReadPtr(const XH_Base_ByteRing *r, uint32_t *contig);

/** @brief 消费 ReadPtr 已读走的 n 字节。 */
void XH_Base_ByteRingConsume(XH_Base_ByteRing *r, uint32_t n);

/**
 * @brief 批量写入。
 * @return 实际写入字节数（空间不足时截断，不部分提交）
 */
uint32_t XH_Base_ByteRingWrite(XH_Base_ByteRing *r, const void *src, uint32_t n);

/**
 * @brief 批量读出。
 * @return 实际读出字节数
 */
uint32_t XH_Base_ByteRingRead(XH_Base_ByteRing *r, void *dst, uint32_t n);

/**
 * @brief 读出但不消费（窥视）。
 * @return 实际读出字节数
 */
uint32_t XH_Base_ByteRingPeek(const XH_Base_ByteRing *r, void *dst, uint32_t n);

/** @brief 丢弃全部已排队数据。 */
void XH_Base_ByteRingClear(XH_Base_ByteRing *r);

/** @brief 丢弃 n 字节（不超过当前可读）。 */
void XH_Base_ByteRingDrop(XH_Base_ByteRing *r, uint32_t n);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XH_RING_H */
