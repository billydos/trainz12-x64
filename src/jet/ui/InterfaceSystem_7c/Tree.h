#pragma once

#include <jet/SmallTypes.h>

namespace Jet {

// The forest stores complete objects at its ends, but all intrusive links point to the node base.
template<class T>
class DLTree {
public:
    T* first = nullptr;
    T* last = nullptr;
    unsigned count = 0;

    ~DLTree() { Clear(); }

    static T* FromNode(DLTreeNode* node) { return static_cast<T*>(node); }
    T* First() const { return first; }
    T* Last() const { return last; }
    unsigned Count() const { return count; }

    bool Contains(const T* item) const
    {
        while (item && item->parent) item = FromNode(item->parent);
        for (T* root = first; root; root = FromNode(root->next))
            if (root == item) return true;
        return false;
    }

    void Add(T* item, T* parent = nullptr)
    {
        item->parent = parent;
        item->prev = parent ? parent->lastChild : static_cast<DLTreeNode*>(last);
        if (item->prev) item->prev->next = item;
        else if (parent) parent->firstChild = item;
        else first = item;
        if (parent) parent->lastChild = item;
        else last = item;
        Added(item);
    }

    void Push(T* item, T* parent = nullptr)
    {
        item->parent = parent;
        item->next = parent ? parent->firstChild : static_cast<DLTreeNode*>(first);
        if (item->next) item->next->prev = item;
        else if (parent) parent->lastChild = item;
        else last = item;
        if (parent) parent->firstChild = item;
        else first = item;
        Added(item);
    }

    void InsertBefore(T* item, T* anchor)
    {
        if (!anchor->prev) return Push(item, FromNode(anchor->parent));
        InsertBetween(item, anchor->parent, anchor->prev, anchor);
    }

    void InsertAfter(T* item, T* anchor)
    {
        if (!anchor->next) return Add(item, FromNode(anchor->parent));
        InsertBetween(item, anchor->parent, anchor, anchor->next);
    }

    // Raw removal leaves links intact. Unlink also detaches the node for reuse.
    void Del(T* item)
    {
        if (item->prev) item->prev->next = item->next;
        else if (item->parent) item->parent->firstChild = item->next;
        else first = FromNode(item->next);
        if (item->next) item->next->prev = item->prev;
        else if (item->parent) item->parent->lastChild = item->prev;
        else last = FromNode(item->prev);
        if (item->parent) item->parent->count -= item->count + 1;
        count -= item->count + 1;
    }

    void Unlink(T* item)
    {
        Del(item);
        item->prev = item->next = item->parent = nullptr;
    }

    void Clear()
    {
        while (T* root = first) {
            DeleteChildren(root);
            Del(root);
            delete root;
        }
    }

private:
    void Added(DLTreeNode* item)
    {
        if (item->parent) item->parent->count += item->count + 1;
        count += item->count + 1;
    }

    void InsertBetween(DLTreeNode* item, DLTreeNode* parent, DLTreeNode* prev, DLTreeNode* next)
    {
        item->parent = parent;
        item->prev = prev;
        item->next = next;
        prev->next = next->prev = item;
        Added(item);
    }

    void DeleteChildren(DLTreeNode* parent)
    {
        for (DLTreeNode* child = parent->firstChild; child;) {
            DLTreeNode* next = child->next;
            if (child->firstChild) DeleteChildren(child);
            parent->count -= child->count + 1;
            // Retail 0xa560 debits the updated parent count, not the child's count.
            count -= parent->count + 1;
            delete FromNode(child);
            child = next;
        }
    }
};
JET_LAYOUT32(sizeof(DLTree<DLTreeNode>) == 0x0c);

}  // namespace Jet
