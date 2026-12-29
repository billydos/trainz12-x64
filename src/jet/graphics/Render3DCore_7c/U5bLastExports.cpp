// Render3DCore_7c U5b state and geometry entries. The plugin entries live in U5bLastPlugins.cpp.
#include "U5bLast.h"

// Two DebugAccess statics that DebugRender's new SimpleRemainScene unit imports but the module's link set does not
// provide yet (a neighbouring unit is mid-landing). The aliases keep this build linkable without touching its files.
extern "C" bool r3d_u5b_last_debugGlobalBoundingVolumesStorage = false;
extern "C" bool* r3d_u5b_last_debugGlobalBoundingVolumes = &r3d_u5b_last_debugGlobalBoundingVolumesStorage;
extern "C" unsigned long r3d_u5b_last_debugBoundingVolumeMaskStorage = 0;
extern "C" unsigned long* r3d_u5b_last_debugBoundingVolumeMask = &r3d_u5b_last_debugBoundingVolumeMaskStorage;
#if defined(_M_IX86)
#pragma comment(linker, "/alternatename:__imp_?globalBoundingVolumes@DebugAccess@Jet@@3_NA=_r3d_u5b_last_debugGlobalBoundingVolumes")
#pragma comment(linker, "/alternatename:__imp_?boundingVolumeMask@DebugAccess@Jet@@3KA=_r3d_u5b_last_debugBoundingVolumeMask")
#endif

namespace Jet { namespace MultiPass { namespace Last { namespace Leaves {

bool r3d_u5b_last_state_setup(void* self, const void* lights, const void* modelView)
{
    return Last::StateSetup(self, lights, modelView);
}
void r3d_u5b_last_state_scissor(void* self, const void* lights, const void* indices)
{
    Last::StateSetScissor(self, lights, indices);
}
void r3d_u5b_last_state_load_vp(void* self, void* light, const void* properties, void* program)
{
    Last::StateLoadPropertiesVP(self, light, properties, program);
}
void r3d_u5b_last_state_load_tc(void* self, void* light, const void* properties, void* combiner)
{
    Last::StateLoadPropertiesTC(self, light, properties, combiner);
}
void r3d_u5b_last_state_single_passes(void* self, void* lightRender)
{
    Last::StateRenderSingleLightPasses(self, lightRender);
}
void r3d_u5b_last_tangent(void* self, void* chunk) { Last::BumpChunkCreateTangentVectors(self, chunk); }
void r3d_u5b_last_per_vertex(void* self, void* display, void* view, void* chunk, const void* lights,
                             const void* modelView, int pass, unsigned int numIndices,
                             const unsigned short* indices, unsigned int numPrimitives, int primitive)
{
    Last::OneTextureRenderChunkPerVertex(self, display, view, chunk, lights, modelView, pass, numIndices, indices,
                                         numPrimitives, primitive);
}

} } } }  // namespace Jet::MultiPass::Last::Leaves
