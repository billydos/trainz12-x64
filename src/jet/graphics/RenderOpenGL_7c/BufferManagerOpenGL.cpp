#include "BufferManagerOpenGL.h"
#include "DisplayObject.h"
#include "OpenGLExtensions.h"

#include <jet/Geometry.h>
#include <jet/Plugin.h>
#include <jet/VCall.h>

#include <cstddef>
#include <cstdint>

namespace Jet {
namespace {
constexpr GLenum kArray = 0x8892, kElements = 0x8893;
constexpr GLenum kStreamDraw = 0x88e0, kStaticDraw = 0x88e4;
constexpr char kManagerGroup[] = "472AE6AB-D9A0-4371-888A-DFD83B189756";

template <class T>
void Load(T& function, const char* name)
{
    const auto address = reinterpret_cast<std::uintptr_t>(wglGetProcAddress(name));
    function = address > 3 && address != UINTPTR_MAX ? reinterpret_cast<T>(address) : nullptr;
}

struct BufferFunctions {
    void (APIENTRY* gen)(GLsizei, GLuint*);
    void (APIENTRY* remove)(GLsizei, const GLuint*);
    void (APIENTRY* bind)(GLenum, GLuint);
    void (APIENTRY* data)(GLenum, std::ptrdiff_t, const void*, GLenum);
    void (APIENTRY* subData)(GLenum, std::ptrdiff_t, std::ptrdiff_t, const void*);
    void (APIENTRY* attribNV)(GLuint, GLint, GLenum, GLsizei, const void*);
} gl{};

struct Guard {
    explicit Guard(CriticalSection& section) : section(section), held(section.Lock(INFINITE)) {}
    ~Guard() { if (held) section.Unlock(); }
    CriticalSection& section;
    bool held;
};
}  // namespace

bool GL::HasVertexAttributePointer()
{
    return gl.attribNV || ext.VertexAttribPointer;
}

void GL::BindVertexAttribute(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride,
                             const void* pointer)
{
    // 0x1a3b0: NV has no normalization argument.
    if (gl.attribNV) gl.attribNV(index, size, type, stride, pointer);
    else ext.VertexAttribPointer(index, size, type, normalized, stride, pointer);
}

void GL::UnbindIndices()
{
    if (gl.bind) gl.bind(kElements, 0);
}

class VertexBufferManagerOpenGLPlugin : public VertexBufferManager, public PluginInstance {
public:
    JET_HEAP_OBJECT

    bool __cdecl Initialize(Display* d, const Options* options) override
    {
        glDisplay = d;
        GL::LoadExtensions();
        useNV = VCall<bool>(d, 0x270, options);
        if (useNV) Load(gl.attribNV, "glVertexAttribPointerNV");
        else gl.attribNV = nullptr;
        if (GL::IsSupported("GL_ARB_vertex_buffer_object")) Load(gl.bind, "glBindBufferARB");
        return VertexBufferManager::Initialize(d, options);
    }

    // GL retains its objects across a mode change (both slots are 0x210f0).
    int __cdecl LoseDevice() override { return true; }
    int __cdecl RestoreDevice() override { return true; }

    void __cdecl FlushState() override
    {
        auto* context = GL::Field<void*>(glDisplay, 0x54);
        GL::SetArrays(context, ~0u);
        GL::SetArrays(context, 0);
    }

    // 61388: slots 5..12 and 23 of the unselected manager share xor eax,eax; ret (0x1e6a0).
    StaticBuffer* __cdecl AllocateVertex(unsigned, unsigned) override { return nullptr; }
    StaticBuffer* __cdecl AllocateIndex(unsigned, bool) override { return nullptr; }
    int __cdecl UploadStreams(const VertexType*, const StreamEntry*, unsigned, unsigned*, bool) override { return 0; }
    int __cdecl UploadStream(const VertexType*, const StaticBuffer*, const void*, unsigned, bool, unsigned*,
                             bool, unsigned) override { return 0; }
    const void* __cdecl UploadIndices(const StaticBuffer*, const void*, unsigned, bool, unsigned*) override { return nullptr; }
    const void* __cdecl UploadDynamicIndices(const void*, unsigned, unsigned*) override { return nullptr; }

    int __cdecl UploadVertices(const VertexType* type, const StaticBuffer* buffer, const void* data, unsigned count,
                               bool dirty, unsigned* first, bool bind) override
    {
        return UploadStream(type, buffer, data, count, dirty, first, bind, 0);
    }

    int __cdecl UploadDynamicVertices(const VertexType* type, const void* data, unsigned count, unsigned* first,
                                      bool bind) override
    {
        return UploadStream(type, nullptr, data, count, false, first, bind, 0);
    }

    int __cdecl SetVertexType(const VertexType* type) override
    {
        GL::SetArrays(GL::Field<void*>(glDisplay, 0x54), type->GetApiData());
        return 0;
    }

    virtual bool __cdecl Supported() { return false; }

    Display* glDisplay = nullptr;  // +0x80, after PluginInstance
    bool useNV = false;
};
JET_LAYOUT32(offsetof(VertexBufferManagerOpenGLPlugin, glDisplay) == 0x80);
JET_LAYOUT32(sizeof(VertexBufferManagerOpenGLPlugin) == 0x94);

// 0x1de30: NoHardware shares two reference-counted tokens. The caller retains the actual arrays.
class VertexBufferManagerOpenGLSW final : public VertexBufferManagerOpenGLPlugin {
public:
    ~VertexBufferManagerOpenGLSW() override
    {
        if (vertices) vertices->ReleaseReference();
        if (indices) indices->ReleaseReference();
    }

    bool __cdecl Supported() override { return true; }

    bool __cdecl Initialize(Display* d, const Options* options) override
    {
        if (!VertexBufferManagerOpenGLPlugin::Initialize(d, options)) return false;
        vertices = new StaticBuffer;
        indices = new StaticBuffer;
        return vertices && indices;
    }

    StaticBuffer* __cdecl AllocateVertex(unsigned, unsigned) override
    {
        vertices->AddReference();
        return vertices;
    }
    StaticBuffer* __cdecl AllocateIndex(unsigned, bool) override
    {
        indices->AddReference();
        return indices;
    }

    int __cdecl UploadStreams(const VertexType* type, const StreamEntry* streams, unsigned, unsigned*, bool bind) override
    {
        if (!bind) return true;
        if (gl.bind) gl.bind(kArray, 0);
        for (unsigned i = 0; i < type->GetNumStreams(); ++i)
            if (!GL::BindStream(glDisplay, type, i, streams[i].data, false)) return false;
        SetVertexType(type);
        return true;
    }

    int __cdecl UploadStream(const VertexType* type, const StaticBuffer*, const void* data, unsigned,
                             bool, unsigned*, bool bind, unsigned stream) override
    {
        if (!bind) return true;
        if (gl.bind) gl.bind(kArray, 0);
        return GL::BindStream(glDisplay, type, stream, data, stream == 0);
    }

    const void* __cdecl UploadIndices(const StaticBuffer*, const void* data, unsigned, bool, unsigned*) override
    {
        GL::UnbindIndices();
        return data;
    }
    const void* __cdecl UploadDynamicIndices(const void* data, unsigned, unsigned*) override
    {
        GL::UnbindIndices();
        return data;
    }

    StaticBuffer* vertices = nullptr;
    StaticBuffer* indices = nullptr;
};
JET_LAYOUT32(offsetof(VertexBufferManagerOpenGLSW, vertices) == 0x88);
JET_LAYOUT32(sizeof(VertexBufferManagerOpenGLSW) == 0x9c);

class VertexBufferManagerOpenGLARB final : public VertexBufferManagerOpenGLPlugin {
public:
    class StaticBufferData final : public StaticBuffer {
    public:
        ~StaticBufferData() override;
        GLuint name;
        unsigned bytes;
        unsigned stride;
        mutable bool dirty = true;
        bool vertex;
    };
    struct DynamicBuffer {
        GLuint name;
        unsigned bytes;
        unsigned offset;
        unsigned next;
    };

    ~VertexBufferManagerOpenGLARB() override
    {
        Guard guard(lock);
        for (auto it = buffers.First(); it != buffers.End(); ++it) {
            gl.remove(1, &(*it)->name);
            (*it)->name = 0;
        }
        for (int i = 0; i < ringSize; ++i) {
            if (vertices[i].name) gl.remove(1, &vertices[i].name);
            if (indices[i].name) gl.remove(1, &indices[i].name);
        }
        if (active == this) active = nullptr;
    }

    bool __cdecl Supported() override { return GL::IsSupported("GL_ARB_vertex_buffer_object"); }

    bool __cdecl Initialize(Display* d, const Options* options) override
    {
        if (!VertexBufferManagerOpenGLPlugin::Initialize(d, options)) return false;
        Load(gl.gen, "glGenBuffersARB");
        Load(gl.remove, "glDeleteBuffersARB");
        Load(gl.data, "glBufferDataARB");
        Load(gl.subData, "glBufferSubDataARB");
        if (!gl.bind || !gl.gen || !gl.remove || !gl.data || !gl.subData) return false;
        if (options) GetConfiguration(options);
        for (int i = 0; i < ringSize; ++i) {
            const int next = i + 1 == ringSize ? 0 : i + 1;
            if (!CreateDynamicVertex(i, dynamicBufferSize, next) || !CreateDynamicIndex(i, dynamicIndexSize, next))
                return false;
        }
        currentVertex = vertices;
        currentIndex = indices;
        active = this;
        return true;
    }

    void __cdecl GetConfiguration(const Options* options) override
    {
        VertexBufferManager::GetConfiguration(options);
        options->Get("NumDynamicVertexBuffers", ringSize, ringSize);
        if (ringSize > 4) ringSize = 4;
    }

    StaticBuffer* __cdecl AllocateVertex(unsigned count, unsigned stride) override
    {
        return Allocate(count, stride, true);
    }
    StaticBuffer* __cdecl AllocateIndex(unsigned count, bool wide) override
    {
        return Allocate(count, wide ? 4u : 2u, false);
    }

    int __cdecl UploadStreams(const VertexType* type, const StreamEntry* streams, unsigned count, unsigned* first,
                              bool bind) override
    {
        const unsigned n = type->GetNumStreams();
        for (unsigned i = 0; i < n; ++i) {
            const auto& s = streams[i];
            if (!UploadStream(type, s.buffer, s.data, count, s.dirty != 0, first, bind, i)) return false;
        }
        return true;
    }

    int __cdecl UploadStream(const VertexType* type, const StaticBuffer* buffer, const void* data, unsigned count,
                             bool force, unsigned* first, bool bind, unsigned stream) override
    {
        *first = 0;
        if (buffer) return UploadStatic(kArray, buffer, data, count, force, bind ? type : nullptr, stream);
        if (stream >= type->GetNumStreams()) return false;
        const unsigned offset = UploadDynamic(kArray, currentVertex, vertices, data, count, type->GetVertexSize(stream));
        if (offset == ~0u) return false;
        return !bind || GL::BindStream(glDisplay, type, stream, reinterpret_cast<const void*>(offset), stream == 0);
    }

    // Static uploads leave the index out-parameter untouched. Dynamic ones return both byte and element offsets.
    const void* __cdecl UploadIndices(const StaticBuffer* buffer, const void* data, unsigned count, bool force,
                                      unsigned*) override
    {
        return UploadStatic(kElements, buffer, data, count, force, nullptr, 0) ? nullptr : INVALID_HANDLE_VALUE;
    }
    const void* __cdecl UploadDynamicIndices(const void* data, unsigned count, unsigned* first) override
    {
        const unsigned offset = UploadDynamic(kElements, currentIndex, indices, data, count, 2);
        *first = offset == ~0u ? 0 : offset / 2;
        return reinterpret_cast<const void*>(offset);
    }

    // 0x19ca0 marks all buffers full. 0x19cd0 advances both rings independently of how full they are.
    void __cdecl ResetDynamicBufferOffsets() override
    {
        for (int i = 0; i < ringSize; ++i) {
            vertices[i].offset = vertices[i].bytes;
            indices[i].offset = indices[i].bytes;
        }
    }
    void __cdecl ResetDynamicBufferForReuse() override
    {
        Advance(currentVertex, vertices);
        Advance(currentIndex, indices);
    }
    unsigned __cdecl GetAllocatedBytes() override { return allocated; }
    int __cdecl ReleaseVertex(StaticBuffer** entry) override { return Remove(entry); }
    int __cdecl ReleaseIndex(StaticBuffer** entry) override { return Remove(entry); }

    virtual bool __cdecl CreateDynamicVertex(unsigned index, unsigned size, unsigned next)
    {
        vertices[index] = {CreateBuffer(size, false, true), size, 0, next};
        return vertices[index].name != 0;
    }
    virtual bool __cdecl CreateDynamicIndex(unsigned index, unsigned size, unsigned next)
    {
        indices[index] = {CreateBuffer(size, false, false), size, 0, next};
        return indices[index].name != 0;
    }
    virtual GLuint __cdecl CreateBuffer(unsigned size, bool isStatic, bool vertex)
    {
        if (size > PTRDIFF_MAX) return 0;
        GLuint name = 0;
        gl.gen(1, &name);
        if (!name) return 0;
        const GLenum target = vertex ? kArray : kElements;
        gl.bind(target, name);
        glGetError();
        gl.data(target, size, nullptr, isStatic ? kStaticDraw : kStreamDraw);
        if (glGetError() != GL_NO_ERROR) {
            gl.remove(1, &name);
            return 0;
        }
        Guard guard(lock);
        allocated += size;
        if (isStatic) stats.v[12] += size;
        return name;
    }

    unsigned allocated = 0;  // +0x88
    int ringSize = 2;
    DynamicBuffer* currentVertex = nullptr;
    DynamicBuffer* currentIndex = nullptr;
    DynamicBuffer vertices[4]{};
    DynamicBuffer indices[4]{};
    FastDynamicArray<StaticBufferData*> buffers;
    // 61388 initializes the deletion queue but never starts its worker. Releases run synchronously.
    CriticalSection queueLock;
    WEvent queueReady{false, true};
    unsigned queueState[5]{};
    bool queueOpen = true;
    Thread* worker = nullptr;
    WEvent completed;
    bool busy = false;
    bool running = true;

private:
    static inline VertexBufferManagerOpenGLARB* active = nullptr;  // 0x3c390

    StaticBuffer* Allocate(unsigned count, unsigned stride, bool vertex)
    {
        if (!stride || count > PTRDIFF_MAX / stride) return nullptr;
        Guard guard(lock);
        const unsigned size = count * stride;
        const GLuint name = CreateBuffer(size, true, vertex);
        if (!name) return nullptr;
        auto* buffer = new StaticBufferData;
        buffer->name = name;
        buffer->bytes = size;
        buffer->stride = stride;
        buffer->vertex = vertex;
        buffers.Add(buffer);
        return buffer;
    }

    int Remove(StaticBuffer** entry)
    {
        Guard guard(lock);
        auto* buffer = static_cast<StaticBufferData*>(*entry);
        allocated -= buffer->bytes;
        stats.v[12] -= buffer->bytes;
        buffers.Remove(buffers.Find(buffer));
        gl.remove(1, &buffer->name);
        buffer->name = 0;
        *entry = nullptr;
        return 0;
    }

    bool UploadStatic(GLenum target, const StaticBuffer* token, const void* data, unsigned count, bool force,
                      const VertexType* bindType, unsigned stream)
    {
        auto* buffer = static_cast<const StaticBufferData*>(token);
        buffer->AddReference();
        gl.bind(target, buffer->name);
        bool ok = !bindType || GL::BindStream(glDisplay, bindType, stream, nullptr, stream == 0);
        if (ok && (force || buffer->dirty)) {
            ok = count <= buffer->bytes / buffer->stride && (!count || data);
            if (ok) {
                gl.subData(target, 0, count * buffer->stride, data);
                buffer->dirty = false;
                if (GL::Field<unsigned long>(glDisplay, 0xf74) != Thread::GetCurrentId()) {
                    gl.bind(target, 0);
                    glFinish();
                }
            }
        }
        buffer->ReleaseReference();
        return ok;
    }

    static void Advance(DynamicBuffer*& current, DynamicBuffer* ring)
    {
        current = &ring[current->next];
        current->offset = 0;
    }

    static unsigned UploadDynamic(GLenum target, DynamicBuffer*& current, DynamicBuffer* ring, const void* data,
                                  unsigned count, unsigned stride)
    {
        if (!stride || count > current->bytes / stride || (count && !data)) return ~0u;
        const unsigned bytes = count * stride;
        if (current->offset >= current->bytes - bytes) Advance(current, ring);
        const unsigned offset = current->offset;
        gl.bind(target, current->name);
        gl.subData(target, offset, bytes, data);
        current->offset += bytes;
        return offset;
    }
};
JET_LAYOUT32(sizeof(VertexBufferManagerOpenGLARB::StaticBufferData) == 0x18);
JET_LAYOUT32(offsetof(VertexBufferManagerOpenGLARB, vertices) == 0x98);
JET_LAYOUT32(offsetof(VertexBufferManagerOpenGLARB, buffers) == 0x118);
JET_LAYOUT32(offsetof(VertexBufferManagerOpenGLARB, worker) == 0x148);
JET_LAYOUT32(sizeof(VertexBufferManagerOpenGLARB) == 0x164);

VertexBufferManagerOpenGLARB::StaticBufferData::~StaticBufferData()
{
    if (!name) return;
    StaticBuffer* entry = this;
    if (vertex) active->ReleaseVertex(&entry);
    else active->ReleaseIndex(&entry);
}

void GL::RegisterBufferManagers()
{
    const UId group(kManagerGroup);
    new PluginFactoryOf<VertexBufferManagerOpenGLARB, VertexBufferManagerOpenGLPlugin>(
        PString("ARB"), UId("DA744349-7B9A-42ca-959D-D975082A9600"), group);
    new PluginFactoryOf<VertexBufferManagerOpenGLSW, VertexBufferManagerOpenGLPlugin>(
        PString("NoHardware"), UId("0B10B91C-AFB0-45b0-9CD0-C341D5820C44"), group);
}

namespace {
struct BufferPlugins : PluginBase {
    static VertexBufferManager* Open(Display* display, const Options* options, const PString& name)
    {
        PluginType* factory = nullptr;
        if (LookupPluginType(&factory, UId(kManagerGroup), name).code) return nullptr;
        auto* manager = static_cast<PluginFactoryBase<VertexBufferManagerOpenGLPlugin>*>(factory)->CreateInstance();
        factory->ReleaseReference();
        if (!manager) return nullptr;
        if (manager->Supported() && manager->Initialize(display, options)) return manager;
        manager->ReleaseReference();
        return nullptr;
    }
};

}  // namespace

void* GL::CreateBufferManager(void* object, const Options* options)
{
    auto* display = static_cast<Display*>(object);
    PString name;
    if (VCall<bool>(display, 0x280, options, &name)) {
        if (auto* manager = BufferPlugins::Open(display, options, name)) return manager;
    }
    return BufferPlugins::Open(display, options, PString("NoHardware"));
}
}  // namespace Jet
