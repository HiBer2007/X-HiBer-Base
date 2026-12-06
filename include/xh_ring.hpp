/**
 * @file    xh_ring.hpp
 * @brief   SPSC 环形缓冲的 C++ 视图：定长字节环 + 定长元素环。
 *
 * 两者都只是对 xh_ring.h / 直接索引逻辑的零额外分配封装，
 * 不引入虚函数、不做动态分配。
 */
#ifndef XH_RING_HPP
#define XH_RING_HPP

#include <cstring>
#include <type_traits>

#include "xh_ring.h"

/** @brief 静态容量的字节环（缓冲内嵌，可整体放进 CCM）。 */
template <uint32_t N>
struct XH_Base_StaticByteRing {
  static_assert(N >= 2, "XH_Base_StaticByteRing: N must be >= 2");

  XH_Base_ByteRing ring;
  uint8_t storage[N];

  XH_Base_StaticByteRing() { XH_Base_ByteRingInit(&ring, storage, N); }

  XH_Base_ByteRing *operator->() { return &ring; }
  const XH_Base_ByteRing *operator->() const { return &ring; }

  uint32_t Write(const void *src, uint32_t n) { return XH_Base_ByteRingWrite(&ring, src, n); }
  uint32_t Read(void *dst, uint32_t n) { return XH_Base_ByteRingRead(&ring, dst, n); }
  uint32_t Size() const { return XH_Base_ByteRingSize(&ring); }
  uint32_t Free() const { return XH_Base_ByteRingFree(&ring); }
  bool Empty() const { return XH_Base_ByteRingIsEmpty(&ring); }
  bool Full() const { return XH_Base_ByteRingIsFull(&ring); }
  void Clear() { XH_Base_ByteRingClear(&ring); }
};

/**
 * @brief 定长元素环（SPSC）。
 *
 * N 必须是 2 的幂，索引回绕用掩码完成。
 * 一进一出；生产者/消费者各占一端，不得跨端调用。
 */
template <typename T, uint32_t N>
class XH_Base_SpscRing {
  static_assert(N >= 2 && XH_IsPow2(N), "XH_Base_SpscRing: N must be a power of two >= 2");
  static_assert(std::is_trivially_copyable<T>::value,
                "XH_Base_SpscRing: T must be trivially copyable");

 public:
  XH_Base_SpscRing() : head_(0), tail_(0) {}

  /** @brief 生产者侧：写入一个元素。 */
  bool Push(const T &value) noexcept {
    if (Full()) {
      return false;
    }
    storage_[head_ & (N - 1u)] = value;
    XH_Dmb();
    head_ = head_ + 1u;
    return true;
  }

  /** @brief 生产者侧：批量写入，返回实际写入元素数。 */
  uint32_t PushBulk(const T *values, uint32_t count) noexcept {
    uint32_t written = 0;
    while (written < count && !Full()) {
      storage_[(head_ + written) & (N - 1u)] = values[written];
      ++written;
    }
    if (written != 0u) {
      XH_Dmb();
      head_ = head_ + written;
    }
    return written;
  }

  /** @brief 消费者侧：取出一个元素。 */
  bool Pop(T *out) noexcept {
    if (Empty()) {
      return false;
    }
    *out = storage_[tail_ & (N - 1u)];
    XH_Dmb();
    tail_ = tail_ + 1u;
    return true;
  }

  /** @brief 消费者侧：窥视最早的元素，不消费。 */
  bool Peek(T *out) const noexcept {
    if (Empty()) {
      return false;
    }
    *out = storage_[tail_ & (N - 1u)];
    return true;
  }

  /** @brief 消费者侧：跳过 n 个元素。 */
  void Drop(uint32_t n) noexcept {
    uint32_t size = Size();
    if (n > size) {
      n = size;
    }
    tail_ = tail_ + n;
  }

  uint32_t Size() const noexcept { return head_ - tail_; }
  uint32_t Free() const noexcept { return N - Size(); }
  uint32_t Capacity() const noexcept { return N; }
  bool Empty() const noexcept { return head_ == tail_; }
  bool Full() const noexcept { return Size() == N; }

  /** @brief 清空（仅生产者或消费者一方、且对端已停止时使用）。 */
  void Clear() noexcept {
    tail_ = head_;
  }

 private:
  alignas(T) T storage_[N];
  volatile uint32_t head_; /**< 仅生产者修改 */
  volatile uint32_t tail_; /**< 仅消费者修改 */
};

#endif /* XH_RING_HPP */
