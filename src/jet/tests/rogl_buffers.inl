// Exercise the public manager slots, including ARB byte offsets and the NoHardware client pointers.
static bool CheckStaticUpload(VertexBufferManager* manager, VertexType* type, unsigned stride)
{
    using ReadBuffer = void(APIENTRY*)(GLenum, std::ptrdiff_t, std::ptrdiff_t, void*);
    const auto readBuffer = reinterpret_cast<ReadBuffer>(wglGetProcAddress("glGetBufferSubDataARB"));
    if (!readBuffer) return false;
    const unsigned before = VCall<unsigned>(manager, 0x4c);
    const unsigned staticBefore = manager->GetBufferStats().v[12];
    const bool vertex = stride == 8;
    auto* buffer = vertex ? VCall<StaticBuffer*>(manager, 0x14, 4u, stride)
                          : VCall<StaticBuffer*>(manager, 0x18, 4u, stride == 4);
    if (!buffer) return false;
    unsigned char source[32], actual[32]{};
    const auto upload = [&](unsigned count, bool force) {
        unsigned first = ~0u;
        if (vertex) return VCall<bool>(manager, 0x20, type, buffer, source, count, force, &first, false) && !first;
        return VCall<const void*>(manager, 0x2c, buffer, source, count, force, &first) == nullptr && first == ~0u;
    };
    const auto matches = [&] {
        readBuffer(vertex ? 0x8892 : 0x8893, 0, 4 * stride, actual);
        return !std::memcmp(actual, source, 4 * stride);
    };
    std::memset(source, 0x19, sizeof(source));
    bool ok = VCall<unsigned>(manager, 0x4c) == before + 4 * stride &&
              manager->GetBufferStats().v[12] == staticBefore + 4 * stride && upload(4, false) && matches();
    std::memset(source, 0x27, sizeof(source));
    ok = ok && upload(4, false);
    std::memset(source, 0x19, sizeof(source));
    ok = ok && matches();
    std::memset(source, 0x27, 2 * stride);
    ok = ok && upload(2, true) && matches() && !upload(5, true) && !upload(~0u, true) && matches();
    const bool released = buffer->ReleaseReference();
    return ok && released && VCall<unsigned>(manager, 0x4c) == before && manager->GetBufferStats().v[12] == staticBefore;
}

static bool CheckDynamicUploads(Display* display, VertexBufferManager* manager, VertexType* type)
{
    const float positions[][3] = {{-1, -1, 0}, {1, -1, 0}, {0, 1, 0}};
    const unsigned short elements[] = {0, 0, 0, 0, 1, 2};
    unsigned first = ~0u;
    VCall<void>(manager, 0x40);
    if (!VCall<bool>(manager, 0x24, type, positions, 3u, &first, true) || first ||
        !VCall<bool>(manager, 0x28, type, nullptr, positions, 3u, false, &first, true, 0u) || first) return false;
    void* pointer = nullptr;
    glGetPointerv(GL_VERTEX_ARRAY_POINTER, &pointer);
    if (pointer != reinterpret_cast<void*>(sizeof(positions))) return false;
    if (VCall<const void*>(manager, 0x30, elements, 1u, &first) || first) return false;
    const auto offset = VCall<unsigned>(manager, 0x30, elements + 1, 5u, &first);
    if (offset != 2 || first != 1) return false;
    glViewport(0, 0, 8, 8);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glColor3f(1, 0, 0);
    VCall<void>(display, 0xe8, type, 3, 1, nullptr, 3u, 0u, nullptr, 3u, 2u, offset);
    unsigned char pixel[4]{};
    glReadPixels(4, 3, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    if (pixel[0] != 255 || pixel[1] || pixel[2]) return false;
    GLint previous = 0, current = 0;
    glGetIntegerv(0x8895, &previous);  // ELEMENT_ARRAY_BUFFER_BINDING_ARB
    VCall<void>(manager, 0x44);
    if (VCall<const void*>(manager, 0x30, elements, 3u, &first) || first) return false;
    glGetIntegerv(0x8895, &current);
    return previous && current && previous != current &&
           VCall<const void*>(manager, 0x30, elements, ~0u, &first) == INVALID_HANDLE_VALUE && !first &&
           !VCall<bool>(manager, 0x24, type, positions, ~0u, &first, false);
}

static bool CheckClientBuffers(Display* display, VertexType* type)
{
    struct Lookup : PluginBase { using PluginBase::LookupPluginType; };
    const UId parent("472AE6AB-D9A0-4371-888A-DFD83B189756");
    const PString name("NoHardware");
    PluginType* factory = nullptr;
    if (Lookup::LookupPluginType(&factory, parent, name).code) return false;
    auto* manager = VCall<VertexBufferManager*>(factory, 0x0c);
    factory->ReleaseReference();
    if (!manager) return false;
    auto* plugin = reinterpret_cast<PluginInstance*>(reinterpret_cast<unsigned char*>(manager) + 0x78);
    Options options;
    bool ok = plugin->GetName() == name && VCall<bool>(manager, 0x5c) && VCall<bool>(manager, 4, display, &options);
    if (ok) {
        auto* v = VCall<StaticBuffer*>(manager, 0x14, 4u, 12u);
        auto* other = VCall<StaticBuffer*>(manager, 0x14, 1u, 8u);
        auto* i = VCall<StaticBuffer*>(manager, 0x18, 3u, false);
        const float positions[][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        const unsigned short indices[] = {2, 1, 0};
        unsigned first = ~0u;
        const VertexBufferManager::StreamEntry stream{positions, v, 1};
        ok = v && v == other && i && i != v && !VCall<unsigned>(manager, 0x4c) &&
             VCall<bool>(manager, 0x1c, type, &stream, 3u, &first, true) &&
             VCall<const void*>(manager, 0x2c, i, indices, 3u, true, &first) == indices &&
             VCall<const void*>(manager, 0x30, indices, 3u, &first) == indices && first == ~0u;
        void* pointer = nullptr;
        glGetPointerv(GL_VERTEX_ARRAY_POINTER, &pointer);
        ok = ok && pointer == positions;
        if (v) v->ReleaseReference();
        if (other) other->ReleaseReference();
        if (i) i->ReleaseReference();
        GL::SetArrays(GL::Field<void*>(display, 0x54), 0);
    }
    const bool released = plugin->ReleaseReference();
    return ok && released;
}

static bool CheckBufferManagers(Jet::Display* display)
{
    auto* manager = display->GetVertexBufferManager();
    if (!manager) return false;
    auto* type = new VertexType(VertexTypeID{});
    type->CreateStreams(1);
    type->CreateItems(0, 1);
    type->AddItem(0, VIT_POSITION, 3, DVertexItemDataType{}, VertexItemSemanticType{}, PString{}, 0,
                  VertexType::BoolEnum{});
    type->SetApiData(display, 1);
    const bool uploads = CheckStaticUpload(manager, type, 2) && CheckStaticUpload(manager, type, 4) &&
                         CheckStaticUpload(manager, type, 8);
    const bool dynamic = CheckDynamicUploads(display, manager, type);
    const bool client = CheckClientBuffers(display, type);
    type->ReleaseReference();
    std::printf("buffer managers: static=%d dynamic=%d client=%d\n", uploads, dynamic, client);
    return uploads && dynamic && client && glGetError() == GL_NO_ERROR;
}
