/**
 * @file    xh_list.h
 * @brief   侵入式双向链表（C ABI），零内存分配。
 *
 * 结构：带哨兵的循环双向链表，count 字段维护长度（O(1) 查询）。
 * 节点由调用方内嵌在自有对象中，链表本身不持有对象内存。
 */
#ifndef XH_LIST_H
#define XH_LIST_H

#include "xh_def.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct XH_Base_ListNode {
  struct XH_Base_ListNode *prev;
  struct XH_Base_ListNode *next;
} XH_Base_ListNode;

typedef struct XH_Base_List {
  XH_Base_ListNode head; /**< 哨兵 */
  uint32_t count;
} XH_Base_List;

/** @brief 节点复位为"未挂载"状态（prev = next = NULL）。 */
void XH_Base_ListNodeInit(XH_Base_ListNode *node);

/** @brief 节点是否已挂载到某个链表。 */
bool XH_Base_ListNodeIsLinked(const XH_Base_ListNode *node);

/** @brief 初始化空链表。 */
void XH_Base_ListInit(XH_Base_List *list);

bool XH_Base_ListIsEmpty(const XH_Base_List *list);
uint32_t XH_Base_ListSize(const XH_Base_List *list);

/**
 * @brief 尾部/头部插入。
 * @note 同一节点重复插入前必须先 XH_Base_ListRemove。
 */
void XH_Base_ListInsertTail(XH_Base_List *list, XH_Base_ListNode *node);
void XH_Base_ListInsertHead(XH_Base_List *list, XH_Base_ListNode *node);

/** @brief 从链表摘除节点（节点未挂载时为空操作）。 */
void XH_Base_ListRemove(XH_Base_List *list, XH_Base_ListNode *node);

/** @brief 摘除并返回首/尾节点（节点被复位为未挂载）。 */
XH_Base_ListNode *XH_Base_ListTakeHead(XH_Base_List *list);
XH_Base_ListNode *XH_Base_ListTakeTail(XH_Base_List *list);

/** @brief 首/尾节点（不移除）；空表返回 NULL。 */
XH_Base_ListNode *XH_Base_ListFirst(XH_Base_List *list);
XH_Base_ListNode *XH_Base_ListLast(XH_Base_List *list);

/** @brief 后继/前驱（哨兵视作空）。 */
XH_Base_ListNode *XH_Base_ListNext(XH_Base_List *list, XH_Base_ListNode *node);
XH_Base_ListNode *XH_Base_ListPrev(XH_Base_List *list, XH_Base_ListNode *node);

/** @brief 节点在链表中的序号（0 起）；未找到返回 -1。 */
int32_t XH_Base_ListIndexOf(XH_Base_List *list, const XH_Base_ListNode *node);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XH_LIST_H */
