#include "AnimationFiles.h"
#include "MovieTexture.h"
#include <initializer_list>

// The original module's abstract slots share the zero-returning routine at RVA 0x1ee00.
extern "C" int __cdecl _purecall() { return 0; }

namespace Jet {

class MovieTextureResourceType final : public ResourceType<MovieTextureResource> {
public:
    using ResourceType::ResourceType;

    const Resource* __cdecl CreateOnTheFly(const PString& name, const ResourceDatabase* owner) const override
    {
        PString source(name);
        if (source.Length() >= 4) source.node = PString::Cache()->Del(source.node, source.Length() - 4, 4);
        if (!File::Exists(owner->GetFileName(PString(source.Text())).Text())) return nullptr;
        return new MovieTextureResource(name, owner);
    }
};

extern "C" void __cdecl JetGetPluginsRender3DFoundation()
{
    const UId group("4C414E80-BBDA-11d4-9AD7-0001025364B8");
    new ResourceType<AnimationResource>(PString("kin"), UId("4C414E8B-BBDA-11d4-9AD7-0001025364B8"), group);
    new ResourceType<AnimationTxtResource>(PString("kintxt"), UId("4C414E8D-BBDA-11d4-9AD7-0001025364B8"), group);
    const UId movie("80CADE1A-B7D9-42f1-A32C-6FCBED3D3AF2");
    for (auto extension : {"avi-tex", "mpg-tex", "mov-tex", "movie.txt"})
        new MovieTextureResourceType(PString(extension), movie, group);
}

}
