// Render3DCore_7c wave 6 tails (Tails3): the AutoTex plugin's key function and the GenericShader chunk path.
//
// AutoTexMaterialPlugin has no constructor of its own in this image (the plugin thunks build it by name), so the
// destructor is the class's key function; defining it out of line makes VS18 emit ??_7AutoTexMaterialPlugin with the
// same seven slots. It only releases the three StdMaterialPlugin cache pointers, which the local StdMaterialPlugin
// destructor already does.
#include <jet/Render3DCoreMaterials.h>
#include <jet/VCall.h>

namespace Jet {

namespace {

const PString pixelProgramFile("PixelProgramFile");
const PString vertexProgramFile("VertexProgramFile");
const PString vertexProgramName("VertexProgramName");

}  // namespace

AutoTexMaterialPlugin::~AutoTexMaterialPlugin() = default;

Material* __cdecl AutoTexMaterialPlugin::CreateInstance(MaterialManager* manager, RenderKernel* kernel) const
{
    const auto* self = reinterpret_cast<const StdMaterialPluginTemplate<AutoTexMaterial>*>(this);
    return self->StdMaterialPluginTemplate<AutoTexMaterial>::CreateInstance(manager, kernel);
}

GenericGeometryChunkSingleStream::GenericGeometryChunkSingleStream(VertexType* type, unsigned int vertices,
    unsigned int primitives, unsigned int indices, unsigned int faceNormals, unsigned int chunkFlags)
    : GeometryChunkSingleStream(vertices, primitives, indices, faceNormals, chunkFlags), offsetTable(nullptr)
{
    vertexType = type;
    if (type) {
        type->AddReference();
        CreateVertexArray(type, vertices);
    }
}

GenericGeometryChunkMultiStream::GenericGeometryChunkMultiStream(VertexType* type, unsigned int vertices,
    unsigned int primitives, unsigned int indices, unsigned int faceNormals, unsigned int chunkFlags)
    : GeometryChunkMultiStream(vertices, primitives, indices, faceNormals, static_cast<int>(chunkFlags), 4),
      arrays(nullptr), offsetTable(nullptr)
{
    vertexType = type;
    if (type) {
        type->AddReference();
        CreateVertexArray(type, vertices);
    }
}

GeometryChunk* __cdecl GenericShaderMaterial::CreateGeometryChunk(unsigned int numVertices,
                                                                  unsigned int numPrimitives,
                                                                  unsigned int numIndices, unsigned int numFaceNormals,
                                                                  GeometryType type,
                                                                  GeometryChunkCreateHint* hint) const
{
    RenderKernel* const kernel = materialManager->kernel;
    Display* const display = kernel->GetDisplay();
    const unsigned chunkFlags = MakeGeometryChunkFlags(type, hint);
    const unsigned bits = hint && (hint->system & 1) ? static_cast<StandardChunkHint*>(hint)->bits : 0;
    const bool software = (bits & 2) && ((bits & 4) || !display->VertexProgramSupport());
    VertexProgram* program = nullptr;
    PString name;
    if (!software) name = GetPropertyString(vertexProgramName);
    const auto* database = hint && (hint->system & 2)
        ? reinterpret_cast<const ResourceDatabase*>(static_cast<DatabaseChunkHint*>(hint)->database) : nullptr;
    if (!software && name != STRING_NOT_FOUND) {
        PreProcessorArray defines;
        PString file("");
        file = GetPropertyString(vertexProgramFile);
        if (file == STRING_NOT_FOUND) file = PString("");
        auto* const manager = VCall<VertexProgramManager*>(display, 0x140);
        if (manager->Create(kernel, program, nullptr, true, name, file, database, &defines).code) return nullptr;
        vertexType = program->GetVertexType();
        vertexType->AddReference();
    } else if (!vertexType) {
        const auto id = (bits & 1) ? PackedVertexPCT::GetVertexTypeID() : PackedVertexPNT::GetVertexTypeID();
        vertexType = VCall<VertexType*>(display, 0x110, id);
    }

    GeometryChunk* chunk;
    if (vertexType->GetNumStreams() == 1) {
        chunk = new GenericGeometryChunkSingleStream(vertexType, numVertices, numPrimitives, numIndices,
                                                     numFaceNormals, chunkFlags);
    } else {
        chunk = new GenericGeometryChunkMultiStream(vertexType, numVertices, numPrimitives, numIndices,
                                                    numFaceNormals, chunkFlags);
    }
    if (program) {
        chunk->SetVertexProgram(program, 0);
        program->ReleaseReference();
    }
    const PString& pixelFile = GetPropertyString(pixelProgramFile);
    if (pixelFile != STRING_NOT_FOUND) {
        auto* const manager = VCall<TextureCombinerManager*>(display, 0x138);
        if (manager->Create(kernel, textureCombiner, pixelFile, database).code) return nullptr;
    }
    if (hint && (hint->version == 1 || (hint->version == 2 && software))) chunk->SetVertexDataDynamic(0, -2, true);
    if (software || (bits & 1)) chunk->SetVertexDataShared(0, 0, false);
    else if (bits & 2) chunk->SetVertexDataShared(0, -3, false);
    if (hint && hint->size == 1) chunk->SetIndexDataDynamic();
    vertexType->ReleaseReference();
    vertexType = nullptr;
    return chunk;
}

}  // namespace Jet
