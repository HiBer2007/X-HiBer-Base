/**
 * @file    xh_base_list.c
 * @brief   侵入式双向链表实现（带哨兵的循环链表，O(1) 增删）。
 */
#include "xh_list.h"

static inline void xh_list_link(XH_Base_ListNode *prev, XH_Base_ListNode *next)
{
  prev->next = next;
  next->prev = prev;
}

void XH_Base_ListNodeInit(XH_Base_ListNode *node)
{
  if (node == nullptr) {
    return;
  }
  node->prev = nullptr;
  node->next = nullptr;
}

bool XH_Base_ListNodeIsLinked(const XH_Base_ListNode *node)
{
  return (node != nullptr) && (node->next != nullptr);
}

void XH_Base_ListInit(XH_Base_List *list)
{
  if (list == nullptr) {
    return;
  }
  list->head.prev = &list->head;
  list->head.next = &list->head;
  list->count = 0u;
}

bool XH_Base_ListIsEmpty(const XH_Base_List *list)
{
  return (list == nullptr) || (list->count == 0u);
}

uint32_t XH_Base_ListSize(const XH_Base_List *list)
{
  return (list == nullptr) ? 0u : list->count;
}

void XH_Base_ListInsertTail(XH_Base_List *list, XH_Base_ListNode *node)
{
  if ((list == nullptr) || (node == nullptr) || XH_Base_ListNodeIsLinked(node)) {
    return;
  }
  XH_Base_ListNode *tail = list->head.prev;
  node->prev = tail;
  node->next = &list->head;
  tail->next = node;
  list->head.prev = node;
  ++list->count;
}

void XH_Base_ListInsertHead(XH_Base_List *list, XH_Base_ListNode *node)
{
  if ((list == nullptr) || (node == nullptr) || XH_Base_ListNodeIsLinked(node)) {
    return;
  }
  XH_Base_ListNode *first = list->head.next;
  node->prev = &list->head;
  node->next = first;
  list->head.next = node;
  first->prev = node;
  ++list->count;
}

void XH_Base_ListRemove(XH_Base_List *list, XH_Base_ListNode *node)
{
  if ((list == nullptr) || (node == nullptr) || !XH_Base_ListNodeIsLinked(node)) {
    return;
  }
  xh_list_link(node->prev, node->next);
  XH_Base_ListNodeInit(node);
  if (list->count != 0u) {
    --list->count;
  }
}

XH_Base_ListNode *XH_Base_ListTakeHead(XH_Base_List *list)
{
  if ((list == nullptr) || (list->count == 0u)) {
    return nullptr;
  }
  XH_Base_ListNode *node = list->head.next;
  XH_Base_ListRemove(list, node);
  return node;
}

XH_Base_ListNode *XH_Base_ListTakeTail(XH_Base_List *list)
{
  if ((list == nullptr) || (list->count == 0u)) {
    return nullptr;
  }
  XH_Base_ListNode *node = list->head.prev;
  XH_Base_ListRemove(list, node);
  return node;
}

XH_Base_ListNode *XH_Base_ListFirst(XH_Base_List *list)
{
  if ((list == nullptr) || (list->count == 0u)) {
    return nullptr;
  }
  return list->head.next;
}

XH_Base_ListNode *XH_Base_ListLast(XH_Base_List *list)
{
  if ((list == nullptr) || (list->count == 0u)) {
    return nullptr;
  }
  return list->head.prev;
}

XH_Base_ListNode *XH_Base_ListNext(XH_Base_List *list, XH_Base_ListNode *node)
{
  if ((list == nullptr) || (node == nullptr) || (node->next == &list->head)) {
    return nullptr;
  }
  return node->next;
}

XH_Base_ListNode *XH_Base_ListPrev(XH_Base_List *list, XH_Base_ListNode *node)
{
  if ((list == nullptr) || (node == nullptr) || (node->prev == &list->head)) {
    return nullptr;
  }
  return node->prev;
}

int32_t XH_Base_ListIndexOf(XH_Base_List *list, const XH_Base_ListNode *node)
{
  if ((list == nullptr) || (node == nullptr) || (list->count == 0u)) {
    return -1;
  }
  int32_t index = 0;
  XH_Base_ListNode *cursor = list->head.next;
  while (cursor != &list->head) {
    if (cursor == node) {
      return index;
    }
    cursor = cursor->next;
    ++index;
  }
  return -1;
}
