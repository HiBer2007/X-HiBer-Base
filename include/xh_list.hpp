/**
 * @file    xh_list.hpp
 * @brief   侵入式链表的类型安全 C++ 视图。
 *
 * 用法：让业务对象继承（或内嵌后转换为）XH_Base_ListNode。
 *   struct Channel : XH_Base_ListNode { ... };
 *   XH_Base_IntrusiveList<Channel> chans;
 *   chans.PushBack(&ch);
 *   Channel *c = chans.PopFront();
 */
#ifndef XH_LIST_HPP
#define XH_LIST_HPP

#include <type_traits>

#include "xh_list.h"

/** @brief 类型化侵入式链表视图（T 必须派生自 XH_Base_ListNode）。 */
template <typename T>
class XH_Base_IntrusiveList {
  static_assert(std::is_base_of<XH_Base_ListNode, T>::value,
                "XH_Base_IntrusiveList: T must derive from XH_Base_ListNode");

 public:
  XH_Base_IntrusiveList() { XH_Base_ListInit(&list_); }

  XH_Base_IntrusiveList(const XH_Base_IntrusiveList &) = delete;
  XH_Base_IntrusiveList &operator=(const XH_Base_IntrusiveList &) = delete;

  void PushBack(T *item) { XH_Base_ListInsertTail(&list_, static_cast<XH_Base_ListNode *>(item)); }
  void PushFront(T *item) { XH_Base_ListInsertHead(&list_, static_cast<XH_Base_ListNode *>(item)); }

  /** @brief 摘除指定元素；返回是否确实在链表中。 */
  bool Remove(T *item) {
    auto *node = static_cast<XH_Base_ListNode *>(item);
    if (!XH_Base_ListNodeIsLinked(node)) {
      return false;
    }
    XH_Base_ListRemove(&list_, node);
    return true;
  }

  T *PopFront() {
    XH_Base_ListNode *node = XH_Base_ListTakeHead(&list_);
    return node == nullptr ? nullptr : static_cast<T *>(node);
  }

  T *PopBack() {
    XH_Base_ListNode *node = XH_Base_ListTakeTail(&list_);
    return node == nullptr ? nullptr : static_cast<T *>(node);
  }

  T *Front() {
    XH_Base_ListNode *node = XH_Base_ListFirst(&list_);
    return node == nullptr ? nullptr : static_cast<T *>(node);
  }

  T *Back() {
    XH_Base_ListNode *node = XH_Base_ListLast(&list_);
    return node == nullptr ? nullptr : static_cast<T *>(node);
  }

  /** @brief 迭代器：顺序访问，配合 Next() 使用。 */
  T *Next(T *item) {
    XH_Base_ListNode *node = XH_Base_ListNext(&list_, static_cast<XH_Base_ListNode *>(item));
    return node == nullptr ? nullptr : static_cast<T *>(node);
  }

  bool Empty() const { return XH_Base_ListIsEmpty(&list_); }
  uint32_t Size() const { return XH_Base_ListSize(&list_); }

  XH_Base_List *Raw() { return &list_; }

 private:
  XH_Base_List list_;
};

#endif /* XH_LIST_HPP */
