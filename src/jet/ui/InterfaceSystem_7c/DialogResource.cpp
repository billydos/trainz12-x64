#include "DialogResource.h"
#include "Dialog.h"

namespace Jet::UI {

DialogResource::DialogResource(const PString& name, const ResourceDatabase* owner)
    : Resource(name, owner), version(0.0f), config(PString(nullptr)) {}
DialogResource::DialogResource(const DialogResource&) = default;
DialogResource& DialogResource::operator=(const DialogResource&) = default;
DialogResource::~DialogResource() = default;

Resource::Result __cdecl DialogResource::LoadTxt(const char* name)
{
    static const PString kNode("Node");
    ConfigParser parser;
    File::Path path(Owner()->GetName().Text());
    path.Add(":");
    path.Add(name);
    if (parser.Parse(path.text).code) return 1;
    version = parser.GetVersion();
    config = parser.Root()(kNode);
    return 0;
}

unsigned int __cdecl DialogResource::CalculateSize() const { return sizeof(DialogResource); }
unsigned int __cdecl DialogResource::CalculateDataSize() const { return 0; }
float __cdecl DialogResource::GetVersion() const { return version; }
unsigned long __cdecl DialogResource::GetCRC() const { return config.Crc(); }

Dialog* __cdecl DialogResource::Create(bool forceDialog)
{
    return static_cast<Dialog*>(Region::CreateInstance(config, forceDialog));
}

DialogInstance::DialogInstance() = default;
DialogInstance::DialogInstance(const DialogInstance&) = default;
DialogInstance& DialogInstance::operator=(const DialogInstance&) = default;
DialogInstance::~DialogInstance() = default;

const PString& DialogInstance::GetName() const { return resource->GetName(); }

float DialogInstance::GetVersion() const
{
    const float version = Lock().code ? 0.0f : static_cast<const DialogResource*>(resource)->GetVersion();
    Unlock();
    return version;
}

unsigned long DialogInstance::GetCRC() const
{
    const unsigned long crc = Lock().code ? 0 : static_cast<const DialogResource*>(resource)->GetCRC();
    Unlock();
    return crc;
}

Dialog* DialogInstance::Create(bool forceDialog)
{
    if (!resource) return nullptr;
    auto* source = static_cast<DialogResource*>(const_cast<Resource*>(resource));
    Dialog* dialog = source->Create(forceDialog);
    if (dialog) {
        dialog->SetResourceDatabase(orig);
        dialog->SetResource(*this);
    }
    return dialog;
}

}  // namespace Jet::UI
