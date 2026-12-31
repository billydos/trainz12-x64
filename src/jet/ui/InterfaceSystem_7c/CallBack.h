#pragma once

#include <jet/InputSystem.h>
#include <jet/SmallTypes.h>

namespace Jet {

class CallBackBase {
public:
    JET_HEAP_OBJECT
    virtual ~CallBackBase() = default;
    // MSVC puts these overloads in reverse order: the argument goes to slot 1.
    virtual void __cdecl Call() = 0;
    virtual void __cdecl Call(const PString& type, void* arg, void* extra) = 0;

    unsigned refs = 0;
};
JET_LAYOUT32(sizeof(CallBackBase) == 8);

template <class T>
class CallCpp : public CallBackBase {
public:
    using Method = void (__cdecl T::*)();
    using MethodWithArg = void (__cdecl T::*)(void*);

    CallCpp(T* object, Method method) : object(object), method(method) {}
    CallCpp(T* object, MethodWithArg method) : object(object), withArg(method) {}

    void __cdecl Call() override
    {
        if (method) (object->*method)();
    }
    void __cdecl Call(const PString&, void* arg, void*) override
    {
        if (withArg) (object->*withArg)(arg);
        else CallCpp::Call();
    }

private:
    T* object;
    alignas(8) Method method = nullptr;
    alignas(8) MethodWithArg withArg = nullptr;
};

class CallBack {
public:
    CallBack() = default;
    explicit CallBack(CallBackBase* target) : target(target)
    {
        if (target) ++target->refs;
    }
    template <class T>
    CallBack(T* object, typename CallCpp<T>::Method method) : CallBack(new CallCpp<T>(object, method)) {}
    template <class T>
    CallBack(T* object, typename CallCpp<T>::MethodWithArg method) : CallBack(new CallCpp<T>(object, method)) {}

    CallBack(const CallBack& other) : CallBack(other.target) {}
    ~CallBack() { Release(); }
    CallBack& operator=(const CallBack& other)
    {
        Release();
        target = other.target;
        if (target) ++target->refs;
        return *this;
    }

    CallBackBase* Target() const { return target; }
    explicit operator bool() const { return target != nullptr; }
    void operator()() const { if (target) target->Call(); }
    void operator()(const PString& type, void* arg, void* extra = nullptr) const
    {
        if (target) target->Call(type, arg, extra);
    }

private:
    void Release()
    {
        if (target && --target->refs == 0) {
            delete target;
            target = nullptr;
        }
    }

    CallBackBase* target = nullptr;
};
JET_LAYOUT32(sizeof(CallBack) == 4);

namespace UI {

struct HotKey : DLListNode {
    JET_HEAP_OBJECT
    HotKey(KeyboardEvent key, const CallBack& callback, bool flag = false) : key(key), callback(callback), flag(flag) {}
    bool Matches(KeyboardEvent event) const { return ((key.data ^ event.data) & 0x00ff00c7) == 0; }

    KeyboardEvent key;
    CallBack callback;
    bool flag;  // State::SaveKey marker
};
JET_LAYOUT32(sizeof(HotKey) == 0x14);

class HotKeyList {
public:
    HotKeyList() { root.next = root.prev = &root; }
    HotKeyList(const HotKeyList&) = delete;
    HotKeyList& operator=(const HotKeyList&) = delete;
    ~HotKeyList() { Clear(); }

    void Bind(KeyboardEvent key, const CallBack& callback, bool flag = false);
    void Append(KeyboardEvent key, const CallBack& callback);
    HotKey* Find(KeyboardEvent key) const;
    bool Check(KeyboardEvent key) const;
    void Remove(HotKey* binding);
    void Clear();

    DLListNode root;
    unsigned count = 0;

private:
    void InsertBefore(DLListNode* next, HotKey* binding);
};
JET_LAYOUT32(sizeof(HotKeyList) == 0x0c);

}  // namespace UI
}  // namespace Jet
