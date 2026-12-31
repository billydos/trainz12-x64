#pragma once

#include <jet/Resource.h>

namespace Jet {

template <class T>
class ResourceReference {
public:
    ResourceReference() = default;
    ResourceReference(const ResourceReference& other) : resource(other.resource)
    {
        if (resource) resource->InlineAddReference();
    }
    ~ResourceReference()
    {
        if (resource) resource->ReleaseReference();
    }
    ResourceReference& operator=(const ResourceReference& other)
    {
        T* old = resource;
        resource = other.resource;
        if (resource) resource->InlineAddReference();
        if (old) old->ReleaseReference();
        return *this;
    }

    // ResourceDatabase::Get already hands the caller one reference.
    void Adopt(T* owned)
    {
        if (resource) resource->ReleaseReference();
        resource = owned;
    }

    T* operator->() const { return resource; }
    explicit operator bool() const { return resource != nullptr; }
    bool operator==(const ResourceReference& other) const { return resource == other.resource; }

private:
    T* resource = nullptr;
};

}  // namespace Jet
