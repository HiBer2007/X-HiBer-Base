/**
 * @file    xh_base_ring.c
 * @brief   SPSC 字节环实现（单生产者/单消费者，无锁）。
 *
 * 索引策略：head/tail 是单调递增的字节计数，实际下标 = 计数 & mask。
 * 发布点插入 DMB，保证"数据先写、索引后发"。
 */
#include "xh_ring.h"

#include <string.h>

XH_Status XH_Base_ByteRingInit(XH_Base_ByteRing *r, void *mem, uint32_t cap)
{
  if ((r == nullptr) || (mem == nullptr)) {
    return XH_STATUS_PTR_NULL;
  }
  if (cap < 2u) {
    return XH_STATUS_ARG_ERR;
  }
  uint32_t actual = XH_Pow2Ceil(cap);
  /* 不允许因为向上取整超出用户给定的内存：超出时回退到向下取整 */
  if (actual > cap) {
    actual >>= 1;
  }
  if (actual < 2u) {
    return XH_STATUS_SIZE_ERR;
  }
  r->buf = (uint8_t *)mem;
  r->mask = actual - 1u;
  r->head = 0u;
  r->tail = 0u;
  return XH_STATUS_OK;
}

uint32_t XH_Base_ByteRingCapacity(const XH_Base_ByteRing *r)
{
  return (r == nullptr) ? 0u : (r->mask + 1u);
}

uint32_t XH_Base_ByteRingSize(const XH_Base_ByteRing *r)
{
  if (r == nullptr) {
    return 0u;
  }
  uint32_t head = r->head;
  XH_CompilerBarrier();
  return head - r->tail;
}

uint32_t XH_Base_ByteRingFree(const XH_Base_ByteRing *r)
{
  if (r == nullptr) {
    return 0u;
  }
  return (r->mask + 1u) - XH_Base_ByteRingSize(r);
}

bool XH_Base_ByteRingIsEmpty(const XH_Base_ByteRing *r)
{
  return XH_Base_ByteRingSize(r) == 0u;
}

bool XH_Base_ByteRingIsFull(const XH_Base_ByteRing *r)
{
  return XH_Base_ByteRingFree(r) == 0u;
}

uint8_t *XH_Base_ByteRingWritePtr(XH_Base_ByteRing *r, uint32_t *contig)
{
  if (contig != nullptr) {
    *contig = 0u;
  }
  if (r == nullptr) {
    return nullptr;
  }
  uint32_t head = r->head;
  uint32_t tail = r->tail;
  XH_CompilerBarrier();
  uint32_t used = head - tail;
  uint32_t cap = r->mask + 1u;
  uint32_t free_bytes = cap - used;
  if (free_bytes == 0u) {
    return nullptr;
  }
  uint32_t offset = head & r->mask;
  uint32_t until_wrap = cap - offset;
  uint32_t n = (free_bytes < until_wrap) ? free_bytes : until_wrap;
  if (contig != nullptr) {
    *contig = n;
  }
  return r->buf + offset;
}

void XH_Base_ByteRingCommitWrite(XH_Base_ByteRing *r, uint32_t n)
{
  if ((r == nullptr) || (n == 0u)) {
    return;
  }
  XH_Dmb(); /* 数据先于索引可见 */
  r->head = r->head + n;
}

const uint8_t *XH_Base_ByteRingReadPtr(const XH_Base_ByteRing *r, uint32_t *contig)
{
  if (contig != nullptr) {
    *contig = 0u;
  }
  if (r == nullptr) {
    return nullptr;
  }
  uint32_t head = r->head;
  XH_CompilerBarrier();
  uint32_t tail = r->tail;
  uint32_t used = head - tail;
  if (used == 0u) {
    return nullptr;
  }
  uint32_t cap = r->mask + 1u;
  uint32_t offset = tail & r->mask;
  uint32_t until_wrap = cap - offset;
  uint32_t n = (used < until_wrap) ? used : until_wrap;
  if (contig != nullptr) {
    *contig = n;
  }
  return r->buf + offset;
}

void XH_Base_ByteRingConsume(XH_Base_ByteRing *r, uint32_t n)
{
  if ((r == nullptr) || (n == 0u)) {
    return;
  }
  XH_Dmb(); /* 数据先读完，再归还空间 */
  r->tail = r->tail + n;
}

uint32_t XH_Base_ByteRingWrite(XH_Base_ByteRing *r, const void *src, uint32_t n)
{
  if ((r == nullptr) || (src == nullptr) || (n == 0u)) {
    return 0u;
  }
  uint32_t total = 0u;
  const uint8_t *p = (const uint8_t *)src;
  while (total < n) {
    uint32_t contig = 0u;
    uint8_t *dst = XH_Base_ByteRingWritePtr(r, &contig);
    if (dst == nullptr) {
      break;
    }
    uint32_t chunk = n - total;
    if (chunk > contig) {
      chunk = contig;
    }
    memcpy(dst, p + total, chunk);
    XH_Base_ByteRingCommitWrite(r, chunk);
    total += chunk;
  }
  return total;
}

uint32_t XH_Base_ByteRingRead(XH_Base_ByteRing *r, void *dst, uint32_t n)
{
  if ((r == nullptr) || (dst == nullptr) || (n == 0u)) {
    return 0u;
  }
  uint32_t total = 0u;
  uint8_t *p = (uint8_t *)dst;
  while (total < n) {
    uint32_t contig = 0u;
    const uint8_t *src = XH_Base_ByteRingReadPtr(r, &contig);
    if (src == nullptr) {
      break;
    }
    uint32_t chunk = n - total;
    if (chunk > contig) {
      chunk = contig;
    }
    memcpy(p + total, src, chunk);
    XH_Base_ByteRingConsume(r, chunk);
    total += chunk;
  }
  return total;
}

uint32_t XH_Base_ByteRingPeek(const XH_Base_ByteRing *r, void *dst, uint32_t n)
{
  if ((r == nullptr) || (dst == nullptr) || (n == 0u)) {
    return 0u;
  }
  uint32_t head = r->head;
  XH_CompilerBarrier();
  uint32_t tail = r->tail;
  uint32_t used = head - tail;
  if (n > used) {
    n = used;
  }
  if (n == 0u) {
    return 0u;
  }
  uint32_t cap = r->mask + 1u;
  uint32_t offset = tail & r->mask;
  uint32_t total = 0u;
  uint8_t *p = (uint8_t *)dst;
  while (total < n) {
    uint32_t until_wrap = cap - offset;
    uint32_t chunk = n - total;
    if (chunk > until_wrap) {
      chunk = until_wrap;
    }
    memcpy(p + total, r->buf + offset, chunk);
    total += chunk;
    offset = (offset + chunk) & r->mask;
  }
  return total;
}

void XH_Base_ByteRingClear(XH_Base_ByteRing *r)
{
  if (r == nullptr) {
    return;
  }
  r->tail = r->head;
}

void XH_Base_ByteRingDrop(XH_Base_ByteRing *r, uint32_t n)
{
  if (r == nullptr) {
    return;
  }
  uint32_t used = XH_Base_ByteRingSize(r);
  if (n > used) {
    n = used;
  }
  XH_Base_ByteRingConsume(r, n);
}
