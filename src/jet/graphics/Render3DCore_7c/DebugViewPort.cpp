// Unit U8 of Render3DCore_7c: Jet::DebugViewPort, transcribed from the TS12 assembly.
//
// 0xfc bytes: the ViewPort base, the source viewport at +0xf4 and a flag word at +0xf8. The constructor builds its
// own default Camera, places it 10 m below and 30 m behind (along +z) the source camera, and points it at the
// source camera position. The visible list is copied from the source, then rebased into the debug camera's view.
#include <jet/Render3DCoreCamera.h>

#include <new>

namespace Jet {

namespace {

using namespace SolidsDetail;

Matrix4 Rotation(const Camera& cam)
{
    Matrix3 r;
    CameraDetail::BuildCachedOrientation(r, cam.GetOrientation());
    return {{r.m[0], r.m[1], r.m[2], 0.0f,
             r.m[3], r.m[4], r.m[5], 0.0f,
             r.m[6], r.m[7], r.m[8], 0.0f,
             0.0f, 0.0f, 0.0f, 1.0f}};
}

// Neither path uses the camera cache. Only Update adds the old (+0) translation, affecting signed zeros.
Matrix4 DebugView(const Camera& cam, bool addTranslation)
{
    const Matrix4 r = Rotation(cam);
    const Vector3& p = cam.GetPosition();
    const float x = SubSS(-0.0f, p.x), y = SubSS(-0.0f, p.y), z = SubSS(-0.0f, p.z);
    Matrix4 view{};
    for (int i = 0; i < 3; ++i) {
        const float* row = r.m + 4 * i;
        view.m[i] = row[0];
        view.m[i + 4] = row[1];
        view.m[i + 8] = row[2];
        // Update multiplies matrix-first; Render (0x22f4b) puts position first except for X in rows 1 and 2.
        // MULSS keeps the first operand's payload when both are NaNs.
        const float zy = addTranslation ? AddSS(MulSS(row[2], z), MulSS(row[1], y))
                                        : AddSS(MulSS(z, row[2]), MulSS(y, row[1]));
        const float t = AddSS(zy, addTranslation || i != 0 ? MulSS(row[0], x) : MulSS(x, row[0]));
        view.m[i + 12] = addTranslation ? AddSS(t, 0.0f) : t;
    }
    view.m[15] = 1.0f;
    return view;
}

}  // namespace

DebugViewPort::DebugViewPort(ViewPort* source)
    : ViewPort(static_cast<Camera*>(nullptr), static_cast<LayerGroup*>(nullptr))
{
    // The base ViewPort constructor ran with no camera; install the debug camera now.
    Camera* debugCamera = static_cast<Camera*>(Alloc::New(sizeof(Camera)));
    if (debugCamera) ::new (debugCamera) Camera();
    SetCamera(debugCamera);

    sourceViewPort = source;
    debugFlags = 0;
    SetName(PString("DebugViewport"));

    Camera* sourceCamera = source ? source->GetCamera() : nullptr;
    if (sourceCamera && debugCamera) {
        const Vector3 p = sourceCamera->GetPosition();
        const Vector3 placed{AddSS(p.x, 0.0f), SubSS(p.y, 10.0f), AddSS(p.z, 30.0f)};
        debugCamera->SetPosition(placed);
        const Vector3 target{p.z, p.x, SubSS(p.y, 10.0f)};
        const Vector3 up{0.0f, 0.0f, 1.0f};
        debugCamera->AlignToTarget(target, up);
    }

    clearColor.r = 0.2f;
    clearColor.g = 0.0f;
    clearColor.b = 0.0f;
    clearColor.a = 1.0f;
    SetPriority(1);
}

DebugViewPort::DebugViewPort(const DebugViewPort& o) : ViewPort(o)
{
    sourceViewPort = o.sourceViewPort;
    debugFlags = o.debugFlags;
}

DebugViewPort& DebugViewPort::operator=(const DebugViewPort& o)
{
    if (this == &o) return *this;
    ViewPort::operator=(o);
    sourceViewPort = o.sourceViewPort;
    debugFlags = o.debugFlags;
    return *this;
}

DebugViewPort::~DebugViewPort()
{
    if (Camera* cam = GetCamera()) VDelete(cam);
}

ViewPort* __cdecl DebugViewPort::GetViewPort() const
{
    return sourceViewPort;
}

// 0x10022890: source rotation * (source translation * debug view), then each model-view * that change of basis.
void __cdecl DebugViewPort::Update(float dt)
{
    if (!IsVisible()) return;
    ViewPort::Update(dt);
    visibleList = sourceViewPort->GetVisibleList();
    if (!visibleList.count) return;

    const Camera& source = *sourceViewPort->GetCamera();
    const Vector3& p = source.GetPosition();
    // Keep the identity's zero products: non-finite coordinates propagate to the other axes.
    const float x0 = MulSS(p.x, 0.0f), y0 = MulSS(p.y, 0.0f), z0 = MulSS(p.z, 0.0f);
    Matrix4 translation{};
    translation.m[0] = translation.m[5] = translation.m[10] = translation.m[15] = 1.0f;
    translation.m[12] = AddSS(AddSS(p.x, z0), y0);
    translation.m[13] = AddSS(AddSS(p.y, x0), z0);
    translation.m[14] = AddSS(AddSS(p.z, x0), y0);
    using CameraDetail::MultiplyMatrix;
    const Matrix4 change = MultiplyMatrix(Rotation(source), MultiplyMatrix(translation, DebugView(*camera, true)));
    for (unsigned long i = 0; i < visibleList.count; ++i) {
        Matrix4& m = visibleList.data[i].matrix;
        m = MultiplyMatrix(m, change);
    }
}

// 0x10022d00: clear stencil, draw the copied elements, then the source camera's frustum even on an empty list.
void __cdecl DebugViewPort::Render()
{
    Display* display = Kernel()->GetDisplay();
    display->SetClearStencil(0);
    VCall<void>(display, 0xd0, 4);  // Clear(stencil)
    display->SetStencilTestMode(false, false);
    for (unsigned long i = 0; i < visibleList.count; ++i) {
        VisibleElement& item = visibleList.data[i];
        item.element->RenderDebug(display, *this, item.matrix, debugFlags);
    }
    Matrix4 view = DebugView(*camera, false);
    sourceViewPort->GetCamera()->RenderDebug(display, *this, view, 0);
}

}  // namespace Jet
