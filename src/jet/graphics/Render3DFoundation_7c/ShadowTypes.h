#pragma once

namespace Jet {

class RenderKernel;
enum AnimatedShadow : int;
enum ShadowType : int;

class ShadowTypes {
public:
    ShadowTypes& operator=(const ShadowTypes&);
    static void __cdecl CheckSupport(RenderKernel* kernel);
    static AnimatedShadow __cdecl CheckHWAnimation(AnimatedShadow animation, RenderKernel* kernel);
    static bool __cdecl GetShadowsAvailable(RenderKernel* kernel);
    static bool __cdecl GetVolumeShadowsAvailable(RenderKernel* kernel);
    static bool __cdecl GetShadowVertexProgramSupport(RenderKernel* kernel);

protected:
    static bool shadowSupport;
    static bool volumeShadowSupport;
    static bool supportChecked;
    static bool vertexProgramSupport;
};

}
