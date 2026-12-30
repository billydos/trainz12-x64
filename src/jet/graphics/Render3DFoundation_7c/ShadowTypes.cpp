#include "ShadowTypes.h"

#include <jet/RenderSystem.h>

namespace Jet {

bool ShadowTypes::shadowSupport;
bool ShadowTypes::volumeShadowSupport;
bool ShadowTypes::supportChecked;
bool ShadowTypes::vertexProgramSupport;

ShadowTypes& ShadowTypes::operator=(const ShadowTypes&) = default;

void __cdecl ShadowTypes::CheckSupport(RenderKernel* kernel)
{
    const Options* options = kernel->GetOS()->GetOptions();
    Display* display = kernel->GetDisplay();
    shadowSupport = !options->Get("noShadows");
    if (shadowSupport) {
        // Disabled checks leave the corresponding cached stencil result untouched.
        if (!options->Get("noVolumeShadows"))
            volumeShadowSupport = VCall<bool>(display, 0x114) && VCall<int>(display, 0x118) >= 8;
        vertexProgramSupport = !options->Get("noHWShadow") && VCall<bool>(display, 0x1c, 17);
    }
    supportChecked = true;
}

AnimatedShadow __cdecl ShadowTypes::CheckHWAnimation(AnimatedShadow animation, RenderKernel* kernel)
{
    if (animation == 2 && !GetShadowVertexProgramSupport(kernel)) return static_cast<AnimatedShadow>(1);
    return animation;
}

bool __cdecl ShadowTypes::GetShadowsAvailable(RenderKernel* kernel)
{
    if (!supportChecked) CheckSupport(kernel);
    return shadowSupport;
}

bool __cdecl ShadowTypes::GetVolumeShadowsAvailable(RenderKernel* kernel)
{
    if (!supportChecked) CheckSupport(kernel);
    return volumeShadowSupport;
}

bool __cdecl ShadowTypes::GetShadowVertexProgramSupport(RenderKernel* kernel)
{
    if (!supportChecked) CheckSupport(kernel);
    return vertexProgramSupport;
}

}
