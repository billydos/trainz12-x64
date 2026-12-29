// Unit U5a (wave 4) of Render3DCore_7c: the render, cache, chunk-creation and display-state paths left forwarded by
// U5a/U5a2.
//
// Every entry here is __cdecl with `this` on the stack (the virtual and ordinary manglings are UBA/MBA/QAA), so the
// bodies are ordinary class members. They read and write the TS12 object offsets, call the same RenderSystem_7c
// exports and the same U4 cache methods the original calls. The U6 chunk templates are constructed locally.
#include <jet/Render3DCoreCaches.h>
#include <jet/Render3DCoreCamera.h>
#include <jet/Render3DCoreGeometry.h>
#include <jet/Render3DCoreMaterials.h>
#include <jet/VertexFormats.h>
#include <jet/VCall.h>

#include <cstdio>
#include <cstddef>
#include <cstring>
#include <new>
#include <xmmintrin.h>

namespace Jet {
namespace {

template <class T>
T& Field(void* p, unsigned offset)
{
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(p) + offset);
}
template <class T>
const T& Field(const void* p, unsigned offset)
{
    return *reinterpret_cast<const T*>(static_cast<const unsigned char*>(p) + offset);
}

float X87(float f)
{
    unsigned int u;
    std::memcpy(&u, &f, 4);
    if ((u & 0x7f800000u) == 0x7f800000u && (u & 0x007fffffu) && !(u & 0x00400000u)) u |= 0x00400000u;
    std::memcpy(&f, &u, 4);
    return f;
}

// the chunk's opacity lives at +0x3c (protected in Geometry.h), the material's at +0x80
float ChunkOpacity(const GeometryChunk* chunk) { return Field<float>(chunk, 0x3c); }
float MaterialOpacity(const Material* material) { return Field<float>(material, 0x80); }

// COMISS 1, product uses the opaque route for unordered products too.
bool CacheOpaque(const Material* material, const GeometryChunk* chunk)
{
    return !(1.0f > MaterialOpacity(material) * ChunkOpacity(chunk));
}

int BlendThreshold(const Material* material)
{
    return static_cast<int>(Field<float>(material, 0x20) * 100.0f + 0.1f);
}

// ---------------------------------------------------------------------------------------------------------------
// display slots the project header does not name; all are __cdecl with Display* first

void DisplaySetModelView(Display* display, const Matrix4* matrix) { VCall<void>(display, 0x54, matrix); }
void DisplaySetTextureMatrix(Display* display, const Matrix4* matrix) { VCall<void>(display, 0x74, 0, matrix); }
void DisplayTextureCoordGen(Display* display, int stage, unsigned mode, unsigned coordinates)
{
    display->SetTextureCoordGen(stage, static_cast<DTexGenMode>(mode), coordinates);
}

// Camera's view matrix: +0x25c dirty flag, +0x1b8 cached transform
const Matrix4* ViewMatrix(ViewPort* view)
{
    if (!view) return nullptr;
    Camera* const camera = Field<Camera*>(view, 0x20);
    if (!camera) return nullptr;
    if (Field<unsigned char>(camera, 0x25c)) {
        struct CameraAccess : Camera {
            void Update() const { UpdateCachedViewTransform(); }
        };
        reinterpret_cast<const CameraAccess*>(camera)->Update();
    }
    return &Field<Matrix4>(camera, 0x1b8);
}

const VertexProgram* ChunkProgram(GeometryChunk* chunk)
{
    return chunk ? chunk->GetVertexProgram(0) : nullptr;
}

// ---------------------------------------------------------------------------------------------------------------
// The standard hint selects a vertex layout and, for hardware animation, a vertex program.
StandardChunkHint* StandardHint(GeometryChunkCreateHint* hint)
{
    return hint && (hint->system & 1) ? static_cast<StandardChunkHint*>(hint) : nullptr;
}

bool ShaderChunkPath(unsigned bits, Display* display)
{
    return (bits & 6) == 2 && display->VertexProgramSupport();
}

struct ChunkSpec {
    unsigned vertices, primitives, indices, faceNormals, flags;
};

template <class Chunk>
GeometryChunk* MakeChunk(const ChunkSpec& spec)
{
    void* const memory = Alloc::New(sizeof(Chunk));
    if (!memory) return nullptr;
    return ::new (memory) Chunk(spec.vertices, spec.primitives, spec.indices, spec.faceNormals, spec.flags);
}

GeometryChunk* FinishChunk(GeometryChunk* chunk, const GeometryChunkCreateHint* hint, unsigned bits, bool hardware)
{
    if (!chunk || !hint) return chunk;
    const bool software = (bits & 2) && !hardware;
    if (hint->version == 1 || (hint->version == 2 && software)) chunk->SetVertexDataDynamic(0, -2, true);
    if (software || (bits & 1)) chunk->SetVertexDataShared(0, 0, false);
    else if (hardware) chunk->SetVertexDataShared(0, -3, false);
    if (hint->size == 1) chunk->SetIndexDataDynamic();
    return chunk;
}

// Packed weights use the same chunk for every count, but index contiguous program tables.
// Count zero reads the preceding entry, which is null before the first table.
enum class AnimationTable : unsigned { Reflective = 0, Sphere = 16, Cube = 32, NoAlpha = 48, Texture = 64, Plain = 80 };

const char* AnimationProgram(unsigned slot)
{
    static constexpr const char* names[] = {
        nullptr,
        "anim1bBasicLightTex2", "anim2bBasicLightTex2", "anim3bBasicLightTex2", "anim4bBasicLightTex2",
        "anim1basicLightTex2", "anim2basicLightTex2", "anim3basicLightTex2", "anim4basicLightTex2",
        "anim1bColoredTex2", "anim2bColoredTex2", "anim3bColoredTex2", "anim4bColoredTex2",
        "anim1ColoredTex2", "anim2ColoredTex2", "anim3ColoredTex2", "anim4ColoredTex2",
        "anim1bBasicLightTex1sphere2", "anim2bBasicLightTex1sphere2",
        "anim3bBasicLightTex1sphere2", "anim4bBasicLightTex1sphere2",
        "anim1basicLightTex1sphere2", "anim2basicLightTex1sphere2",
        "anim3basicLightTex1sphere2", "anim4basicLightTex1sphere2",
        "anim1bColoredTex1sphere2", "anim2bColoredTex1sphere2", "anim3bColoredTex1sphere2", "anim4bColoredTex1sphere2",
        "anim1ColoredTex1sphere2", "anim2ColoredTex1sphere2", "anim3ColoredTex1sphere2", "anim4ColoredTex1sphere2",
        "anim1bBasicLightTex1cube2", "anim2bBasicLightTex1cube2", "anim3bBasicLightTex1cube2", "anim4bBasicLightTex1cube2",
        "anim1basicLightTex1cube2", "anim2basicLightTex1cube2", "anim3basicLightTex1cube2", "anim4basicLightTex1cube2",
        "anim1bColoredTex1cube2", "anim2bColoredTex1cube2", "anim3bColoredTex1cube2", "anim4bColoredTex1cube2",
        "anim1ColoredTex1cube2", "anim2ColoredTex1cube2", "anim3ColoredTex1cube2", "anim4ColoredTex1cube2",
        "anim1bBasicLightTex1", "anim2bBasicLightTex1", "anim3bBasicLightTex1", "anim4bBasicLightTex1",
        "anim1basicLightTex1", "anim2basicLightTex1", "anim3basicLightTex1", "anim4basicLightTex1",
        "anim1bColoredTex1", "anim2bColoredTex1", "anim3bColoredTex1", "anim4bColoredTex1",
        "anim1ColoredTex1", "anim2ColoredTex1", "anim3ColoredTex1", "anim4ColoredTex1",
        "anim1bBasicLight", "anim2bBasicLight", "anim3bBasicLight", "anim4bBasicLight",
        "anim1basicLight", "anim2basicLight", "anim3basicLight", "anim4basicLight",
        "anim1bColored", "anim2bColored", "anim3bColored", "anim4bColored",
        "anim1Colored", "anim2Colored", "anim3Colored", "anim4Colored",
    };
    // NoAlpha and Texture have identical names.
    return names[slot > static_cast<unsigned>(AnimationTable::Texture) ? slot - 16 : slot];
}

GeometryChunk* CreateMaterialChunk(AnimationTable table, const Material* material, unsigned vertices,
                                   unsigned primitives, unsigned indices, unsigned faceNormals,
                                   Material::GeometryType type, GeometryChunkCreateHint* hint)
{
    const bool textured = table != AnimationTable::Plain;
    using Factory = GeometryChunk* (*)(const ChunkSpec&);
    // Columns: unanimated, packed weights, then one to four floating-point weights.
    static constexpr Factory factories[][6] = {
        {MakeChunk<PackedVertexPNGeometryChunk>, MakeChunk<PackedVertexPWb4INGeometryChunk>,
         MakeChunk<PackedVertexPW1INGeometryChunk>, MakeChunk<PackedVertexPW2INGeometryChunk>,
         MakeChunk<PackedVertexPW3INGeometryChunk>, MakeChunk<PackedVertexPW4INGeometryChunk>},
        {MakeChunk<PackedVertexPCGeometryNmlChunk>, MakeChunk<PackedVertexPWb4ICGeometryNmlChunk>,
         MakeChunk<PackedVertexPW1ICGeometryNmlChunk>, MakeChunk<PackedVertexPW2ICGeometryNmlChunk>,
         MakeChunk<PackedVertexPW3ICGeometryNmlChunk>, MakeChunk<PackedVertexPW4ICGeometryNmlChunk>},
        {MakeChunk<PackedVertexPNTGeometryChunk>, MakeChunk<PackedVertexPWb4INTGeometryChunk>,
         MakeChunk<PackedVertexPW1INTGeometryChunk>, MakeChunk<PackedVertexPW2INTGeometryChunk>,
         MakeChunk<PackedVertexPW3INTGeometryChunk>, MakeChunk<PackedVertexPW4INTGeometryChunk>},
        {MakeChunk<PackedVertexPCTGeometryNmlChunk>, MakeChunk<PackedVertexPWb4ICTGeometryNmlChunk>,
         MakeChunk<PackedVertexPW1ICTGeometryNmlChunk>, MakeChunk<PackedVertexPW2ICTGeometryNmlChunk>,
         MakeChunk<PackedVertexPW3ICTGeometryNmlChunk>, MakeChunk<PackedVertexPW4ICTGeometryNmlChunk>},
        {MakeChunk<PackedVertexPNTTGeometryChunk>, MakeChunk<PackedVertexPWb4INTTGeometryChunk>,
         MakeChunk<PackedVertexPW1INTTGeometryChunk>, MakeChunk<PackedVertexPW2INTTGeometryChunk>,
         MakeChunk<PackedVertexPW3INTTGeometryChunk>, MakeChunk<PackedVertexPW4INTTGeometryChunk>},
        {MakeChunk<PackedVertexPCTTGeometryNmlChunk>, MakeChunk<PackedVertexPWb4ICTTGeometryNmlChunk>,
         MakeChunk<PackedVertexPW1ICTTGeometryNmlChunk>, MakeChunk<PackedVertexPW2ICTTGeometryNmlChunk>,
         MakeChunk<PackedVertexPW3ICTTGeometryNmlChunk>, MakeChunk<PackedVertexPW4ICTTGeometryNmlChunk>},
        // Generated reflection coordinates need inline normals for colored fixed and packed vertices.
        {MakeChunk<PackedVertexPCNTGeometryChunk>, MakeChunk<PackedVertexPWb4ICNTGeometryChunk>,
         MakeChunk<PackedVertexPW1ICTGeometryNmlChunk>, MakeChunk<PackedVertexPW2ICTGeometryNmlChunk>,
         MakeChunk<PackedVertexPW3ICTGeometryNmlChunk>, MakeChunk<PackedVertexPW4ICTGeometryNmlChunk>},
    };
    RenderKernel* const kernel = material->materialManager->kernel;
    Display* const display = kernel->GetDisplay();
    const ChunkSpec spec{vertices, primitives, indices, faceNormals, Material::MakeGeometryChunkFlags(type, hint)};
    const auto* standard = StandardHint(hint);
    const unsigned bits = standard ? standard->bits : 0;
    const bool hardware = ShaderChunkPath(bits, display);
    unsigned row = (textured ? 2 : 0) + (bits & 1);
    if (table == AnimationTable::Reflective) {
        const auto* reflection = static_cast<const ReflectiveMaterial*>(material);
        const bool cube = hardware && reflection->cubeTexture.Get()->GetDimension() == static_cast<TextureDimension>(1);
        const bool sphereGen = (reflection->flags2 & 1) != 0;
        const bool cubeGen = cube && (reflection->flags2 & 2);
        // The layout accepts either generator, but the program must match the texture dimension.
        if (!sphereGen && !cubeGen) row = 4 + (bits & 1);
        else if (bits & 1) row = 6;
        if (cubeGen) table = AnimationTable::Cube;
        else if (!cube && sphereGen) table = AnimationTable::Sphere;
    }
    const auto& make = factories[row];
    if (!hardware) return FinishChunk(make[0](spec), hint, bits, false);

    PreProcessorArray defines;
    const unsigned weights = standard->a;
    char value[20];
    std::snprintf(value, sizeof value, "%d", static_cast<int>(standard->b * 3 + (textured ? 20 : 19)));
    defines.Add(PreProcessorDefine("%MAXCONST", value));
    if ((bits & 8) && (weights < 1 || weights > 4)) return nullptr;
    const unsigned base = static_cast<unsigned>(table) + ((bits & 1) ? 8 : 0) + ((bits & 8) ? 4 : 0);
    if (weights > 96 - base) return nullptr;
    const char* const name = AnimationProgram(base + weights);
    GeometryChunk* const chunk = make[(bits & 8) ? weights + 1 : 1](spec);
    if (!chunk) return nullptr;
    auto* const manager = VCall<VertexProgramManager*>(display, 0x140);
    VertexProgram* program;
    if (manager->Create(kernel, program, nullptr, false, PString(name), PString(""), nullptr, &defines).code) {
        chunk->ReleaseReference();
        return nullptr;
    }
    chunk->SetVertexProgram(program, 0);
    program->ReleaseReference();
    return FinishChunk(chunk, hint, bits, true);
}

// ---------------------------------------------------------------------------------------------------------------
// GenericShader's texture ring: circular 0x14-byte blocks {next, prev, count, items[1]}, item {int type, Texture*}

struct RingBlock {
    RingBlock* next;
    RingBlock* prev;
    unsigned int count;
};
struct RingItem {
    int type;
    Texture* texture;
};
static_assert(sizeof(RingBlock) == 0x0c, "ring block head");

RingItem* Items(RingBlock* block) { return reinterpret_cast<RingItem*>(reinterpret_cast<unsigned char*>(block) + 0x0c); }
const RingItem* Items(const RingBlock* block)
{
    return reinterpret_cast<const RingItem*>(reinterpret_cast<const unsigned char*>(block) + 0x0c);
}

template <class F>
void ForEachRingItem(const void* head, F f)
{
    RingBlock* const first = const_cast<RingBlock*>(static_cast<const RingBlock*>(head));
    if (!first) return;
    RingBlock* block = first;
    for (;;) {
        RingItem* const items = Items(block);
        for (unsigned int i = 0; i < block->count; ++i) f(items[i]);
        block = block->next;
        if (block == first || !block) return;
    }
}

RingItem* FindRingItem(void* head, int type)
{
    RingItem* found = nullptr;
    ForEachRingItem(head, [&](RingItem& item) {
        if (!found && item.type == type) found = &item;
    });
    return found;
}

void AppendRingItem(void** headSlot, int type, Texture* texture)
{
    RingBlock* const head = static_cast<RingBlock*>(*headSlot);
    RingBlock* block;
    if (!head) {
        block = static_cast<RingBlock*>(Alloc::New(0x14));
        block->count = 0;
        *headSlot = block;
        block->next = block;
        block->prev = block;
    } else {
        block = head->prev;
        if (block->count == 1) {
            auto* const made = static_cast<RingBlock*>(Alloc::New(0x14));
            made->count = 0;
            made->next = head;
            made->prev = block;
            head->prev = made;
            block->next = made;
            block = made;
        }
    }
    RingItem* const item = Items(block) + block->count;
    ++block->count;
    item->type = type;
    item->texture = texture;
    if (texture) texture->AddReference();
}

Texture* GenericShaderGetTexture(const GenericShaderMaterial* self, int type)
{
    RingItem* const item = FindRingItem(const_cast<GenericShaderMaterial*>(self)->textureRing, type);
    return item ? item->texture : nullptr;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// NoTextureMaterial

GeometryChunk* __cdecl NoTextureMaterial::CreateGeometryChunk(unsigned int vertices, unsigned int primitives,
                                                              unsigned int indices, unsigned int faceNormals,
                                                              GeometryType type, GeometryChunkCreateHint* hint) const
{
    return CreateMaterialChunk(AnimationTable::Plain, this, vertices, primitives, indices, faceNormals, type, hint);
}

void __cdecl NoTextureMaterial::CacheChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                           const DisplayLightPtrList* lights, const Matrix4* modelView) const
{
    if (CacheOpaque(this, chunk)) {
        MaterialChunkCache::singleton->Add(display, view, this, chunk, lights, modelView);
        return;
    }
    if (BlendThreshold(this) < 0x122)
        AlphaBlendCache::singleton->Add(display, view, this, chunk, lights, modelView);
    else
        UnsortedAlphaBlendCache::singleton->Add(this, chunk, lights, modelView, 0.0f);
}

void __cdecl NoTextureMaterial::RenderChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                            const DisplayLightPtrList* lights, const Matrix4* modelView,
                                            int pass) const
{
    (void)pass;
    const VertexProgram* const program = ChunkProgram(chunk);
    SetDisplayState(display);
    const Matrix4* viewMatrix = nullptr;
    float opacity;
    if (view) {
        opacity = ChunkOpacity(chunk) * MaterialOpacity(this);
        viewMatrix = ViewMatrix(view);
        SetLightingState(display, viewMatrix, chunk, program, lights, modelView, opacity, false);
    } else {
        opacity = MaterialOpacity(this) * ChunkOpacity(chunk);
        SetLightingState(display, nullptr, chunk, program, lights, modelView, opacity, false);
        viewMatrix = modelView;
    }
    DisplaySetModelView(display, modelView);
    if (chunk) chunk->RenderGeometry(display, view, program, true, 0);
    ClearDisplayState(display);
}

void __cdecl NoTextureMaterial::RenderNumChunks(Display* display, ViewPort* view, GeometryChunk** chunks,
                                                const DisplayLightPtrList** lights, const Matrix4** modelViews,
                                                unsigned int numChunks, int pass) const
{
    (void)pass;
    SetDisplayState(display);
    const Matrix4* viewMatrix = ViewMatrix(view);
    for (unsigned int i = 0; i < numChunks; ++i) {
        GeometryChunk* const chunk = chunks[i];
        const VertexProgram* const program = ChunkProgram(chunk);
        float opacity;
        const Matrix4* modelView = modelViews[i];
        if (view) {
            opacity = ChunkOpacity(chunk) * MaterialOpacity(this);
            SetLightingState(display, viewMatrix, chunk, program, lights[i], modelView, opacity, false);
        } else {
            opacity = MaterialOpacity(this) * ChunkOpacity(chunk);
            SetLightingState(display, nullptr, chunk, program, lights[i], modelView, opacity, false);
            viewMatrix = modelView;
        }
        DisplaySetModelView(display, modelView);
        if (chunk) chunk->RenderGeometry(display, view, program, true, 0);
    }
    ClearDisplayState(display);
}

void __cdecl NoTextureMaterial::RenderPrimitives(Display* display, ViewPort* view, GeometryChunk* chunk,
                                                 const DisplayLightPtrList* lights, const Matrix4* modelView,
                                                 unsigned int numIndices, const unsigned short* indices,
                                                 unsigned int numPrimitives, DPrimitive primitive, int pass) const
{
    (void)pass;
    const VertexProgram* const program = ChunkProgram(chunk);
    SetDisplayState(display);
    float opacity;
    const Matrix4* viewMatrix = nullptr;
    if (view) {
        opacity = ChunkOpacity(chunk) * MaterialOpacity(this);
        viewMatrix = ViewMatrix(view);
        SetLightingState(display, viewMatrix, chunk, program, lights, modelView, opacity, false);
    } else {
        opacity = MaterialOpacity(this) * ChunkOpacity(chunk);
        SetLightingState(display, nullptr, chunk, program, lights, modelView, opacity, false);
        viewMatrix = modelView;
    }
    DisplaySetModelView(display, modelView);
    if (chunk)
        chunk->RenderPrimitives(display, view, program, numIndices, indices, numPrimitives, primitive, true, 0);
    ClearDisplayState(display);
}

// ---------------------------------------------------------------------------------------------------------------
// OneTextureMaterial

GeometryChunk* __cdecl OneTextureMaterial::CreateGeometryChunk(unsigned int vertices, unsigned int primitives,
                                                               unsigned int indices, unsigned int faceNormals,
                                                               GeometryType type, GeometryChunkCreateHint* hint) const
{
    return CreateMaterialChunk(AnimationTable::Texture, this, vertices, primitives, indices, faceNormals, type, hint);
}

void __cdecl OneTextureMaterial::CacheChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                            const DisplayLightPtrList* lights, const Matrix4* modelView) const
{
    OneTextureMaterial* const self = const_cast<OneTextureMaterial*>(this);
    if (self->alphaHint == static_cast<TextureAlpha>(-1)) {
        if (self->IsLoaded().code == 0) self->CacheAlphaHint();
    }
    if (self->alphaHint != static_cast<TextureAlpha>(1) && CacheOpaque(this, chunk)) {
        if (self->alphaHint == static_cast<TextureAlpha>(2))
            AlphaMaskCache::singleton->Add(this, chunk, lights, modelView);
        else
            MaterialChunkCache::singleton->Add(display, view, this, chunk, lights, modelView);
        return;
    }
    if (BlendThreshold(this) < 0x122)
        AlphaBlendCache::singleton->Add(display, view, this, chunk, lights, modelView);
    else
        UnsortedAlphaBlendCache::singleton->Add(this, chunk, lights, modelView, 0.0f);
}

void __cdecl OneTextureMaterial::RenderChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                             const DisplayLightPtrList* lights, const Matrix4* modelView,
                                             int pass) const
{
    (void)pass;
    const VertexProgram* const program = ChunkProgram(chunk);
    SetDisplayState(display);
    float opacity;
    const Matrix4* viewMatrix = nullptr;
    if (view) {
        opacity = ChunkOpacity(chunk) * MaterialOpacity(this);
        viewMatrix = ViewMatrix(view);
        SetLightingState(display, viewMatrix, chunk, program, lights, modelView, opacity, false);
    } else {
        opacity = MaterialOpacity(this) * ChunkOpacity(chunk);
        SetLightingState(display, nullptr, chunk, program, lights, modelView, opacity, false);
        viewMatrix = modelView;
    }
    DisplaySetModelView(display, modelView);
    if (chunk) chunk->RenderGeometry(display, view, program, true, 0);
    ClearDisplayState(display);
}

void __cdecl OneTextureMaterial::RenderNumChunks(Display* display, ViewPort* view, GeometryChunk** chunks,
                                                 const DisplayLightPtrList** lights, const Matrix4** modelViews,
                                                 unsigned int numChunks, int pass) const
{
    (void)pass;
    SetDisplayState(display);
    const Matrix4* cameraView = ViewMatrix(view);
    for (unsigned int i = 0; i < numChunks; ++i) {
        GeometryChunk* const chunk = chunks[i];
        const VertexProgram* const program = ChunkProgram(chunk);
        const Matrix4* const modelView = modelViews[i];
        float opacity;
        if (view) {
            opacity = ChunkOpacity(chunk) * MaterialOpacity(this);
            SetLightingState(display, cameraView, chunk, program, lights[i], modelView, opacity, false);
        } else {
            opacity = MaterialOpacity(this) * ChunkOpacity(chunk);
            SetLightingState(display, nullptr, chunk, program, lights[i], modelView, opacity, false);
        }
        DisplaySetModelView(display, modelView);
        if (chunk) chunk->RenderGeometry(display, view, program, true, 0);
    }
    ClearDisplayState(display);
}

void __cdecl OneTextureMaterial::RenderPrimitives(Display* display, ViewPort* view, GeometryChunk* chunk,
                                                  const DisplayLightPtrList* lights, const Matrix4* modelView,
                                                  unsigned int numIndices, const unsigned short* indices,
                                                  unsigned int numPrimitives, DPrimitive primitive, int pass) const
{
    (void)pass;
    const VertexProgram* const program = ChunkProgram(chunk);
    SetDisplayState(display);
    float opacity;
    const Matrix4* viewMatrix = nullptr;
    if (view) {
        opacity = ChunkOpacity(chunk) * MaterialOpacity(this);
        viewMatrix = ViewMatrix(view);
        SetLightingState(display, viewMatrix, chunk, program, lights, modelView, opacity, false);
    } else {
        opacity = MaterialOpacity(this) * ChunkOpacity(chunk);
        SetLightingState(display, nullptr, chunk, program, lights, modelView, opacity, false);
        viewMatrix = modelView;
    }
    DisplaySetModelView(display, modelView);
    if (chunk)
        chunk->RenderPrimitives(display, view, program, numIndices, indices, numPrimitives, primitive, true, 0);
    ClearDisplayState(display);
}

// ---------------------------------------------------------------------------------------------------------------
// OneTextureNoAlphaMaterial

GeometryChunk* __cdecl OneTextureNoAlphaMaterial::CreateGeometryChunk(
    unsigned int vertices, unsigned int primitives, unsigned int indices, unsigned int faceNormals, GeometryType type,
    GeometryChunkCreateHint* hint) const
{
    return CreateMaterialChunk(AnimationTable::NoAlpha, this, vertices, primitives, indices, faceNormals, type, hint);
}

void __cdecl OneTextureNoAlphaMaterial::CacheChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                                   const DisplayLightPtrList* lights,
                                                   const Matrix4* modelView) const
{
    MaterialChunkCache::singleton->Add(display, view, this, chunk, lights, modelView);
}

void __cdecl OneTextureNoAlphaMaterial::RenderChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                                    const DisplayLightPtrList* lights, const Matrix4* modelView,
                                                    int pass) const
{
    OneTextureMaterial::RenderChunk(display, view, chunk, lights, modelView, pass);
}

void __cdecl OneTextureNoAlphaMaterial::RenderNumChunks(Display* display, ViewPort* view, GeometryChunk** chunks,
                                                        const DisplayLightPtrList** lights,
                                                        const Matrix4** modelViews, unsigned int numChunks,
                                                        int pass) const
{
    OneTextureMaterial::RenderNumChunks(display, view, chunks, lights, modelViews, numChunks, pass);
}

void __cdecl OneTextureNoAlphaMaterial::RenderPrimitives(
    Display* display, ViewPort* view, GeometryChunk* chunk, const DisplayLightPtrList* lights,
    const Matrix4* modelView, unsigned int numIndices, const unsigned short* indices, unsigned int numPrimitives,
    DPrimitive primitive, int pass) const
{
    OneTextureMaterial::RenderPrimitives(display, view, chunk, lights, modelView, numIndices, indices, numPrimitives,
                                         primitive, pass);
}

// ---------------------------------------------------------------------------------------------------------------
// BillboardMaterial

void __cdecl BillboardMaterial::RenderChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                            const DisplayLightPtrList* lights, const Matrix4* modelView,
                                            int pass) const
{
    (void)pass;
    const VertexProgram* const program = ChunkProgram(chunk);
    SetDisplayState(display);

    // the billboard keeps the translation row of the model-view matrix and replaces the rotation with identity
    Matrix4 billboard;
    std::memset(&billboard, 0, sizeof billboard);
    billboard.m[12] = modelView->m[12];
    billboard.m[13] = modelView->m[13];
    billboard.m[14] = modelView->m[14];
    billboard.m[0] = 1.0f;
    billboard.m[5] = 1.0f;
    billboard.m[10] = 1.0f;
    billboard.m[15] = 1.0f;
    DisplaySetModelView(display, &billboard);

    float opacity;
    if (view) {
        opacity = ChunkOpacity(chunk) * MaterialOpacity(this);
        const Matrix4* const viewMatrix = ViewMatrix(view);
        SetLightingState(display, viewMatrix, chunk, program, lights, &billboard, opacity, false);
    } else {
        opacity = MaterialOpacity(this) * ChunkOpacity(chunk);
        SetLightingState(display, nullptr, chunk, program, lights, &billboard, opacity, false);
    }
    if (chunk) chunk->RenderGeometry(display, view, program, true, 0);
    ClearDisplayState(display);
}

void __cdecl BillboardMaterial::RenderNumChunks(Display* display, ViewPort* view, GeometryChunk** chunks,
                                                const DisplayLightPtrList** lights, const Matrix4** modelViews,
                                                unsigned int numChunks, int pass) const
{
    (void)pass;
    SetDisplayState(display);
    const Matrix4* const cameraView = ViewMatrix(view);
    for (unsigned int i = 0; i < numChunks; ++i) {
        GeometryChunk* const chunk = chunks[i];
        const VertexProgram* const program = ChunkProgram(chunk);
        Matrix4 billboard;
        std::memset(&billboard, 0, sizeof billboard);
        billboard.m[12] = modelViews[i]->m[12];
        billboard.m[13] = modelViews[i]->m[13];
        billboard.m[14] = modelViews[i]->m[14];
        billboard.m[0] = 1.0f;
        billboard.m[5] = 1.0f;
        billboard.m[10] = 1.0f;
        billboard.m[15] = 1.0f;
        DisplaySetModelView(display, &billboard);
        float opacity;
        if (view) {
            opacity = ChunkOpacity(chunk) * MaterialOpacity(this);
            SetLightingState(display, cameraView, chunk, program, lights[i], &billboard, opacity, false);
        } else {
            opacity = MaterialOpacity(this) * ChunkOpacity(chunk);
            SetLightingState(display, nullptr, chunk, program, lights[i], &billboard, opacity, false);
        }
        if (chunk) chunk->RenderGeometry(display, view, program, true, 0);
    }
    ClearDisplayState(display);
}

void __cdecl BillboardMaterial::RenderPrimitives(Display* display, ViewPort* view, GeometryChunk* chunk,
                                                 const DisplayLightPtrList* lights, const Matrix4* modelView,
                                                 unsigned int numIndices, const unsigned short* indices,
                                                 unsigned int numPrimitives, DPrimitive primitive, int pass) const
{
    (void)pass;
    const VertexProgram* const program = ChunkProgram(chunk);
    SetDisplayState(display);
    Matrix4 billboard;
    std::memset(&billboard, 0, sizeof billboard);
    billboard.m[12] = modelView->m[12];
    billboard.m[13] = modelView->m[13];
    billboard.m[14] = modelView->m[14];
    billboard.m[0] = 1.0f;
    billboard.m[5] = 1.0f;
    billboard.m[10] = 1.0f;
    billboard.m[15] = 1.0f;
    DisplaySetModelView(display, &billboard);
    float opacity;
    if (view) {
        opacity = ChunkOpacity(chunk) * MaterialOpacity(this);
        SetLightingState(display, ViewMatrix(view), chunk, program, lights, &billboard, opacity, false);
    } else {
        opacity = MaterialOpacity(this) * ChunkOpacity(chunk);
        SetLightingState(display, nullptr, chunk, program, lights, &billboard, opacity, false);
    }
    if (chunk)
        chunk->RenderPrimitives(display, view, program, numIndices, indices, numPrimitives, primitive, true, 0);
    ClearDisplayState(display);
}

// ---------------------------------------------------------------------------------------------------------------
// ColorOneTextureMaterial (the render paths are the one-texture body; only the chunk type differs)

GeometryChunk* __cdecl ColorOneTextureMaterial::CreateGeometryChunk(
    unsigned int vertices, unsigned int primitives, unsigned int indices, unsigned int faceNormals, GeometryType type,
    GeometryChunkCreateHint* hint) const
{
    Display* const display = materialManager->kernel->GetDisplay();
    auto* const standard = StandardHint(hint);
    if (standard) {
        const bool hardware = ShaderChunkPath(standard->bits, display);
        if (standard->bits & 1) standard->bits &= 0xe;
        if (hardware) standard->bits |= 4;
    }
    const ChunkSpec spec{vertices, primitives, indices, faceNormals, MakeGeometryChunkFlags(type, hint)};
    return FinishChunk(MakeChunk<PackedVertexPCNTGeometryChunk>(spec), hint, standard ? standard->bits : 0, false);
}

void __cdecl ColorOneTextureMaterial::RenderChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                                  const DisplayLightPtrList* lights, const Matrix4* modelView,
                                                  int pass) const
{
    OneTextureMaterial::RenderChunk(display, view, chunk, lights, modelView, pass);
}
void __cdecl ColorOneTextureMaterial::RenderNumChunks(Display* display, ViewPort* view, GeometryChunk** chunks,
                                                      const DisplayLightPtrList** lights,
                                                      const Matrix4** modelViews, unsigned int numChunks,
                                                      int pass) const
{
    OneTextureMaterial::RenderNumChunks(display, view, chunks, lights, modelViews, numChunks, pass);
}
void __cdecl ColorOneTextureMaterial::RenderPrimitives(
    Display* display, ViewPort* view, GeometryChunk* chunk, const DisplayLightPtrList* lights,
    const Matrix4* modelView, unsigned int numIndices, const unsigned short* indices, unsigned int numPrimitives,
    DPrimitive primitive, int pass) const
{
    OneTextureMaterial::RenderPrimitives(display, view, chunk, lights, modelView, numIndices, indices, numPrimitives,
                                         primitive, pass);
}

// ---------------------------------------------------------------------------------------------------------------
// AutoTexMaterial

GeometryChunk* __cdecl AutoTexMaterial::CreateGeometryChunk(unsigned int vertices, unsigned int primitives,
                                                            unsigned int indices, unsigned int faceNormals,
                                                            GeometryType type, GeometryChunkCreateHint* hint) const
{
    const ChunkSpec spec{vertices, primitives, indices, faceNormals, MakeGeometryChunkFlags(type, hint)};
    const auto* standard = StandardHint(hint);
    const unsigned bits = standard ? standard->bits : 0;
    GeometryChunk* const chunk = (bits & 1) ? MakeChunk<PackedVertexPCGeometryNmlChunk>(spec)
                                            : MakeChunk<PackedVertexPNGeometryChunk>(spec);
    return FinishChunk(chunk, hint, bits, false);
}

void __cdecl AutoTexMaterial::SetDisplayState(Display* display) const
{
    display->SetTextureCoordGen(0, static_cast<DTexGenMode>(2), 2);
    const float a = textureGeneration[0];
    const float b = textureGeneration[1];
    const float c = textureGeneration[2];
    const float d = textureGeneration[3];
    Matrix4 matrix;
    std::memset(&matrix, 0, sizeof matrix);
    matrix.m[0] = a;
    matrix.m[5] = b;
    matrix.m[10] = 1.0f;
    matrix.m[12] = c * a;
    matrix.m[13] = d * b;
    matrix.m[15] = 1.0f;
    DisplaySetTextureMatrix(display, &matrix);
    OneTextureMaterial::SetDisplayState(display);
}

void __cdecl AutoTexMaterial::RenderChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                          const DisplayLightPtrList* lights, const Matrix4* modelView,
                                          int pass) const
{
    OneTextureMaterial::RenderChunk(display, view, chunk, lights, modelView, pass);
}
void __cdecl AutoTexMaterial::RenderNumChunks(Display* display, ViewPort* view, GeometryChunk** chunks,
                                              const DisplayLightPtrList** lights, const Matrix4** modelViews,
                                              unsigned int numChunks, int pass) const
{
    OneTextureMaterial::RenderNumChunks(display, view, chunks, lights, modelViews, numChunks, pass);
}
void __cdecl AutoTexMaterial::RenderPrimitives(Display* display, ViewPort* view, GeometryChunk* chunk,
                                               const DisplayLightPtrList* lights, const Matrix4* modelView,
                                               unsigned int numIndices, const unsigned short* indices,
                                               unsigned int numPrimitives, DPrimitive primitive, int pass) const
{
    OneTextureMaterial::RenderPrimitives(display, view, chunk, lights, modelView, numIndices, indices, numPrimitives,
                                         primitive, pass);
}

// ---------------------------------------------------------------------------------------------------------------
// MVHSelectMaterial

void __cdecl MVHSelectMaterial::CacheChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                           const DisplayLightPtrList* lights, const Matrix4* modelView) const
{
    OneTextureMaterial::CacheChunk(display, view, chunk, lights, modelView);
}

void __cdecl MVHSelectMaterial::RenderChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                            const DisplayLightPtrList* lights, const Matrix4* modelView,
                                            int pass) const
{
    SetDisplayState(display);
    OneTextureMaterial::RenderChunk(display, view, chunk, lights, modelView, pass);
    ClearDisplayState(display);
}

void __cdecl MVHSelectMaterial::RenderNumChunks(Display* display, ViewPort* view, GeometryChunk** chunks,
                                                const DisplayLightPtrList** lights, const Matrix4** modelViews,
                                                unsigned int numChunks, int pass) const
{
    SetDisplayState(display);
    OneTextureMaterial::RenderNumChunks(display, view, chunks, lights, modelViews, numChunks, pass);
    ClearDisplayState(display);
}

void __cdecl MVHSelectMaterial::RenderPrimitives(
    Display* display, ViewPort* view, GeometryChunk* chunk, const DisplayLightPtrList* lights,
    const Matrix4* modelView, unsigned int numIndices, const unsigned short* indices, unsigned int numPrimitives,
    DPrimitive primitive, int pass) const
{
    SetDisplayState(display);
    OneTextureMaterial::RenderPrimitives(display, view, chunk, lights, modelView, numIndices, indices, numPrimitives,
                                         primitive, pass);
    ClearDisplayState(display);
}

// ---------------------------------------------------------------------------------------------------------------
// ReflectiveMaterial / GlossMaterial state

GeometryChunk* __cdecl ReflectiveMaterial::CreateGeometryChunk(unsigned int vertices, unsigned int primitives,
                                                               unsigned int indices, unsigned int faceNormals,
                                                               GeometryType type, GeometryChunkCreateHint* hint) const
{
    return CreateMaterialChunk(AnimationTable::Reflective, this, vertices, primitives, indices, faceNormals, type, hint);
}

void __cdecl ReflectiveMaterial::Bind(Display* display, ViewPort*, unsigned int pass)
{
    if (pass == 0) SetDisplayState(display, false);
}

void __cdecl GlossMaterial::Bind(Display* display, ViewPort*, unsigned int pass)
{
    if (pass == 0) ReflectiveMaterial::SetDisplayState(display, false);
}

void __cdecl ReflectiveMaterial::SetDisplayState(Display* display, bool update) const
{
    OneTextureMaterial::SetDisplayState(display);
    // bit 2 follows the display's state byte +0x75 bit 0
    const unsigned char state = display->State()[0x75];
    unsigned char f = flags2;
    f = static_cast<unsigned char>((f & ~4u) | ((state & 1u) << 2));
    Field<unsigned char>(const_cast<ReflectiveMaterial*>(this), 0xb8) = f;

    if (contextCount == 0 || !cubeTexture.Get() || contextCount < 2) return;
    Texture* const cube = const_cast<ReflectiveMaterial*>(this)->cubeTexture.Get();
    cube->Bind(1);
    if (!cube->IsAvailable()) return;
    if (update) {
        if (cube->GetDimension() == static_cast<TextureDimension>(1)) {
            if (f & 2) display->SetTextureCoordGen(1, static_cast<DTexGenMode>(5), 3);
        } else if (f & 1) {
            display->SetTextureCoordGen(1, static_cast<DTexGenMode>(3), 2);
        }
        display->SetLocalViewSpecularMode(true);
    }
    for (unsigned int i = 0; i < contextCount; ++i) {
        const Color color{reflectivity, reflectivity, reflectivity, reflectivity};
        VCall<void>(display, 0x130, i, &color);
        VCall<void>(display, 0x128, contextData[i]);
    }
}

void __cdecl ReflectiveMaterial::InitInstance(ReflectiveMaterial& instance) const
{
    Texture* const cube = const_cast<ReflectiveMaterial*>(this)->cubeTexture.Get();
    if (cube) cube->AddReference();
    instance.cubeTexture = cube;
    instance.reflectivity = reflectivity;
    instance.contextCount = contextCount;
    instance.contextData = contextData;
    instance.flags2 = static_cast<unsigned char>((instance.flags2 & ~3u) | (flags2 & 3u));
    // the 0x40-byte cube-map matrix is copied through x87 (fld/fstp), which quiets a signalling NaN
    for (unsigned int i = 0; i < 16; ++i)
        Field<float>(&instance, 0xbc + i * 4) = X87(Field<float>(this, 0xbc + i * 4));
    Material::InitInstance(instance);
    Texture* const texture = const_cast<ReflectiveMaterial*>(this)->texture.Get();
    if (texture) texture->AddReference();
    instance.texture = texture;
}

void __cdecl GlossMaterial::InitInstance(GlossMaterial& instance) const
{
    ReflectiveMaterial::InitInstance(instance);
}

void __cdecl GlossMaterial::CacheChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                       const DisplayLightPtrList* lights, const Matrix4* modelView) const
{
    if (!(flags2 & 1)) SetSphericalTexureCoordinates(chunk, modelView);
    OneTextureMaterial::CacheChunk(display, view, chunk, lights, modelView);
}

void __cdecl ReflectiveMaterial::SetSphericalTexureCoordinates(GeometryChunk* chunk, const Matrix4* matrix)
{
    if (!chunk || !matrix) return;
    // The original's item views return their {stride, data} pair through a hidden stack buffer (the record has a
    // non-trivial copy), so the two const views are called with the original's 4-argument ABI.
    struct ItemView {
        unsigned int stride;
        const void* data;
    };
    using ItemViewFn = void(__cdecl*)(void* self, ItemView* out, int type, int stream);
    ItemView position, normal, uv;
    std::memset(&position, 0, sizeof position);
    std::memset(&normal, 0, sizeof normal);
    std::memset(&uv, 0, sizeof uv);
    void** const vtable = *reinterpret_cast<void***>(chunk);
    reinterpret_cast<ItemViewFn>(vtable[0xc4 / 4])(chunk, &position, 1, 0);
    reinterpret_cast<ItemViewFn>(vtable[0xc4 / 4])(chunk, &normal, 4, 0);
    reinterpret_cast<ItemViewFn>(vtable[0xbc / 4])(chunk, &uv, 0x10, 0);
    if (!position.stride || !normal.data || !uv.data) return;

    const float* const m = matrix->m;
    const unsigned int count = chunk->GetNumVertices();
    const unsigned char* n = reinterpret_cast<const unsigned char*>(normal.data);
    const unsigned char* t = reinterpret_cast<const unsigned char*>(uv.data);
    // the position stream is what the original validates; it is not read in the loop
    (void)position;
    for (unsigned int i = 0; i < count; ++i) {
        const float* const nf = reinterpret_cast<const float*>(n);
        float* const tf = const_cast<float*>(reinterpret_cast<const float*>(t));
        // the original computes v first, then u, with this exact SSE operand order (0x1005aaea): every ADDSS
        // keeps the first product as its destination, which is what selects the NaN payload inside the loop
        __m128 v = _mm_mul_ss(_mm_load_ss(&nf[0]), _mm_load_ss(&m[1]));
        v = _mm_add_ss(v, _mm_mul_ss(_mm_load_ss(&nf[1]), _mm_load_ss(&m[5])));
        v = _mm_add_ss(v, _mm_mul_ss(_mm_load_ss(&nf[2]), _mm_load_ss(&m[9])));
        __m128 u = _mm_mul_ss(_mm_load_ss(&nf[1]), _mm_load_ss(&m[4]));
        u = _mm_add_ss(u, _mm_mul_ss(_mm_load_ss(&nf[2]), _mm_load_ss(&m[8])));
        u = _mm_add_ss(u, _mm_mul_ss(_mm_load_ss(&nf[0]), _mm_load_ss(&m[0])));
        const __m128 half = _mm_set_ss(0.5f);
        u = _mm_mul_ss(u, half);
        v = _mm_mul_ss(v, _mm_set_ss(-0.5f));
        u = _mm_add_ss(u, half);
        v = _mm_add_ss(v, half);
        _mm_store_ss(&tf[0], u);
        _mm_store_ss(&tf[1], v);
        n += normal.stride;
        t += uv.stride;
    }
    chunk->SetVertexDataDirty(true, 0, -2);
}

// ---------------------------------------------------------------------------------------------------------------
// GenericShaderMaterial

void __cdecl GenericShaderMaterial::CacheChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                               const DisplayLightPtrList* lights, const Matrix4* modelView) const
{
    if (alphaHint != static_cast<TextureAlpha>(1) && CacheOpaque(this, chunk))
        static_cast<MaterialChunkCache*>(chunkCache)->Add(display, view, this, chunk, lights, modelView);
    else
        static_cast<AlphaBlendCache*>(alphaBlendCache)->Add(display, view, this, chunk, lights, modelView);
}

void __cdecl GenericShaderMaterial::RenderChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                                const DisplayLightPtrList* lights, const Matrix4* modelView,
                                                int pass) const
{
    (void)pass;
    const VertexProgram* const program = ChunkProgram(chunk);
    SetDisplayState(display);
    float opacity;
    const Matrix4* viewMatrix = nullptr;
    if (view) {
        opacity = ChunkOpacity(chunk) * MaterialOpacity(this);
        viewMatrix = ViewMatrix(view);
        SetLightingState(display, viewMatrix, chunk, program, lights, modelView, opacity, false);
    } else {
        opacity = MaterialOpacity(this) * ChunkOpacity(chunk);
        SetLightingState(display, nullptr, chunk, program, lights, modelView, opacity, false);
        viewMatrix = modelView;
    }
    DisplaySetModelView(display, modelView);
    if (chunk) chunk->RenderGeometry(display, view, program, true, 0);
    ClearDisplayState(display);
}

void __cdecl GenericShaderMaterial::RenderNumChunks(Display* display, ViewPort* view, GeometryChunk** chunks,
                                                    const DisplayLightPtrList** lights, const Matrix4** modelViews,
                                                    unsigned int numChunks, int pass) const
{
    (void)pass;
    SetDisplayState(display);
    const Matrix4* const cameraView = ViewMatrix(view);
    for (unsigned int i = 0; i < numChunks; ++i) {
        GeometryChunk* const chunk = chunks[i];
        const VertexProgram* const program = ChunkProgram(chunk);
        const Matrix4* const modelView = modelViews[i];
        float opacity;
        if (view) {
            opacity = ChunkOpacity(chunk) * MaterialOpacity(this);
            SetLightingState(display, cameraView, chunk, program, lights[i], modelView, opacity, false);
        } else {
            opacity = MaterialOpacity(this) * ChunkOpacity(chunk);
            SetLightingState(display, nullptr, chunk, program, lights[i], modelView, opacity, false);
        }
        DisplaySetModelView(display, modelView);
        if (chunk) chunk->RenderGeometry(display, view, program, true, 0);
    }
    ClearDisplayState(display);
}

void __cdecl GenericShaderMaterial::RenderPrimitives(
    Display* display, ViewPort* view, GeometryChunk* chunk, const DisplayLightPtrList* lights,
    const Matrix4* modelView, unsigned int numIndices, const unsigned short* indices, unsigned int numPrimitives,
    DPrimitive primitive, int pass) const
{
    (void)pass;
    const VertexProgram* const program = ChunkProgram(chunk);
    SetDisplayState(display);
    float opacity;
    const Matrix4* viewMatrix = nullptr;
    if (view) {
        opacity = ChunkOpacity(chunk) * MaterialOpacity(this);
        viewMatrix = ViewMatrix(view);
        SetLightingState(display, viewMatrix, chunk, program, lights, modelView, opacity, false);
    } else {
        opacity = MaterialOpacity(this) * ChunkOpacity(chunk);
        SetLightingState(display, nullptr, chunk, program, lights, modelView, opacity, false);
        viewMatrix = modelView;
    }
    DisplaySetModelView(display, modelView);
    if (chunk)
        chunk->RenderPrimitives(display, view, program, numIndices, indices, numPrimitives, primitive, true, 0);
    ClearDisplayState(display);
}

void __cdecl GenericShaderMaterial::InitInstance(GenericShaderMaterial& instance) const
{
    Material::InitInstance(instance);
    ForEachRingItem(textureRing, [&](RingItem& item) {
        AppendRingItem(&instance.textureRing, item.type, item.texture);
    });
}

Material::Result __cdecl GenericShaderMaterial::SetTexture(int type, const ResourceDatabase* db,
                                                           const PString& name, float amount,
                                                           const String& request)
{
    if (static_cast<unsigned int>(type) > 0xf) return Result(2);
    TextureManager* const textures = Field<TextureManager*>(materialManager, 0xc);
    void** const vtable = *reinterpret_cast<void***>(textures);
    Texture* const texture = reinterpret_cast<Texture* (__cdecl*)(TextureManager*, const ResourceDatabase*,
                                                                  const PString*, const void*)>(vtable[3])(
        textures, db, &name, &request);
    RingItem* const item = FindRingItem(textureRing, type);
    if (item) {
        Texture* const old = item->texture;
        item->texture = texture;
        if (old) old->ReleaseReference();
    } else if (texture) {
        AppendRingItem(&textureRing, type, texture);
        texture->ReleaseReference();
    }
    if (!texture) return Result(3);
    texture->SetResourcePriority(X87(resourcePriority));
    if (type == 6) alphaHint = static_cast<TextureAlpha>(1);
    SetTextureDefinition(type, name, X87(amount));
    return Result(0);
}

Material::Result __cdecl GenericShaderMaterial::SetTexture(int type, const AutoReference<Texture>& reference,
                                                           float amount)
{
    if (static_cast<unsigned int>(type) > 0xf) return Result(2);
    Texture* const texture = const_cast<AutoReference<Texture>&>(reference).Get();
    if (!texture) return Result(3);
    RingItem* const item = FindRingItem(textureRing, type);
    if (item) {
        Texture* const old = item->texture;
        item->texture = texture;
        texture->AddReference();
        if (old) old->ReleaseReference();
    } else {
        AppendRingItem(&textureRing, type, texture);
    }
    texture->SetResourcePriority(X87(resourcePriority));
    if (type == 6) alphaHint = static_cast<TextureAlpha>(1);
    SetTextureDefinition(type, Field<PString>(texture, 0x10), X87(amount));
    return Result(0);
}

}  // namespace Jet
