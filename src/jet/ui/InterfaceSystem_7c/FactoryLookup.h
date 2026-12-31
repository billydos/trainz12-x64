#pragma once

#include <jet/Plugin.h>

namespace Jet::UI {

// A lookup pins its plugin library through construction, including exceptional exits.
template<class Base>
struct FactoryLookup : PluginBase {
    FactoryLookup(const UId& group, const PString& name)
    {
        PluginType* type = nullptr;
        if (LookupPluginType(&type, group, name).code == 0)
            factory = static_cast<PluginFactoryBase<Base>*>(type);
    }
    ~FactoryLookup()
    {
        if (factory) factory->ReleaseReference();
    }
    FactoryLookup(const FactoryLookup&) = delete;
    PluginFactoryBase<Base>* factory = nullptr;
};

}  // namespace Jet::UI
