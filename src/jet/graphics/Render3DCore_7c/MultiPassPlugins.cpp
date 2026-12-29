// Unit U5b of Render3DCore_7c: the multipass material plugins' IsSupported, transcribed from 0x369a0, 0x39910 and
// 0x33010.
//
// Three capability codes (0x15, 0x11, 0x1b) are asked of the Display's virtual slot 0x1c, short-circuiting on the
// first false. On failure the caller's PString is set to the plugin family's fallback material type; the original
// writes the interned node by hand (destroy the old node, then lock, ++node refs, ++cache live refs, unlock), which
// this unit repeats through the same PStringCache so the cache accounting stays identical.
#include <jet/Render3DCoreMultiPass.h>

#include <jet/PString.h>

namespace Jet {
namespace MultiPass {

namespace {

bool DisplaySupports(void* display, int capability)
{
    void** const vtable = *reinterpret_cast<void***>(display);
    return reinterpret_cast<bool(__cdecl*)(void*, int)>(vtable[0x1c / 4])(display, capability);
}

// The original's inline PString assignment: the old node is destroyed even when the new one is the same node.
void AssignType(PString& out, const PString& type)
{
    if (out.node && PString::Cache()) PString::Cache()->Destroy(out.node);
    PStringCache::Node* const node = type.node;
    if (node) {
        PString::Cache()->Lock();
        ++node->refs;
        ++PString::Cache()->liveRefs;
        PString::Cache()->Unlock();
    }
    out.node = node;
}

bool IsSupported(const PString& fallback, void* display, PString& out)
{
    if (DisplaySupports(display, 0x15) && DisplaySupports(display, 0x11) && DisplaySupports(display, 0x1b))
        return true;
    AssignType(out, fallback);
    return false;
}

}  // namespace

}  // namespace MultiPass
}  // namespace Jet

namespace Jet {
namespace MultiPass {
namespace Leaves {

bool r3d_u5b_supported_notexture(void* self, void* display, Jet::PString& out)
{
    (void)self;
    return IsSupported(NoTextureMaterial::UNDECORATED_TYPE, display, out);
}

// 0x39910 is both MultiPassBumpMaterialPlugin::IsSupported and MultiPassOneTextureMaterialPlugin::IsSupported, and
// falls back to OneTextureMaterial's type.
bool r3d_u5b_supported_onetexture(void* self, void* display, Jet::PString& out)
{
    (void)self;
    return IsSupported(OneTextureMaterial::UNDECORATED_TYPE, display, out);
}

bool r3d_u5b_supported_bumpspec(void* self, void* display, Jet::PString& out)
{
    (void)self;
    return IsSupported(MultiPassBumpMaterial::UNDECORATED_TYPE, display, out);
}
}  // namespace Leaves
}  // namespace MultiPass
}  // namespace Jet
