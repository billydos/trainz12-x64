// Render3DCore_7c U5b last wave (U5bLast): the multipass render-state property/scissor/pass bodies, the bump chunk
// tangent generator and the one-texture per-vertex path.
//
// The exported entries are plain cdecl functions whose first stack argument is `this`, exactly like the original
// (the mangled names are __cdecl members). Object layouts are read at the offsets established by wave 5 and by the
// original's assembly.
#pragma once

#include "U5bFinal.h"

#include <jet/Render3DCoreLights.h>

namespace Jet {
namespace MultiPass {
namespace Last {

struct RectI {
    int x, y, w, h;
};
JET_LAYOUT32(sizeof(RectI) == 0x10);

// The three fast paths need a little arithmetic on the state block; the rest of the state is opaque.
constexpr unsigned int kStateSize = 0x120;

// MultiPassRenderState::StateSetup (0x39d30)
bool __cdecl StateSetup(void* self, const void* lights, const void* modelView);
// MultiPassRenderState::SetScissor (0x3c150)
void __cdecl StateSetScissor(void* self, const void* lights, const void* indices);
// MultiPassRenderState::LoadRenderProperties (0x3a870 / 0x3b4b0)
void __cdecl StateLoadPropertiesVP(void* self, void* light, const void* properties, void* program);
void __cdecl StateLoadPropertiesTC(void* self, void* light, const void* properties, void* combiner);
// MultiPassRenderState::RenderSingleLightPasses (0x3c3d0)
void __cdecl StateRenderSingleLightPasses(void* self, void* lightRender);

// MultiPassBumpChunkBase::CreateTangentVectors (0x2c250)
void __cdecl BumpChunkCreateTangentVectors(void* self, void* chunk);

// MultiPassOneTextureMaterial::RenderChunkPerVertex (0x37510)
void __cdecl OneTextureRenderChunkPerVertex(void* self, void* display, void* view, void* chunk, const void* lights,
                                            const void* modelView, int pass, unsigned int numIndices,
                                            const unsigned short* indices, unsigned int numPrimitives,
                                            int primitive);

// Built-in program registrations replayed by RegisterBuiltInPrograms.
struct BuiltInProgram {
    bool vertex;
    const char* name;
    const char* text;
};
extern const BuiltInProgram kBumpPrograms[];
extern const unsigned int kBumpProgramCount;
extern const BuiltInProgram kBumpspecPrograms[];
extern const unsigned int kBumpspecProgramCount;
extern const BuiltInProgram kNotexturePrograms[];
extern const unsigned int kNotextureProgramCount;
extern const BuiltInProgram kOnetexturePrograms[];
extern const unsigned int kOnetextureProgramCount;

}  // namespace Last
}  // namespace MultiPass
}  // namespace Jet
