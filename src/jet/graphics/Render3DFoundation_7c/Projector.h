#pragma once

#include <jet/InputSystem.h>
#include <jet/Render3DCoreParticle.h>
#include <jet/Texture.h>

namespace Jet {

class Geometry;

class TextureProjector : public Projector, public Particle {
public:
    TextureProjector(RenderKernel* kernel, bool lit, const Texture* texture, bool clip, bool dynamic, bool flipY);
    TextureProjector(const TextureProjector& source);
    TextureProjector& operator=(const TextureProjector& source);
    ~TextureProjector() override;
    JET_HEAP_OBJECT

    static bool __cdecl Init(RenderKernel* kernel);
    void __cdecl Draw(Display* display, ViewPort* port) override;
    virtual void __cdecl SetRange(float value);
    Particle* __cdecl CreateInstance() const override;
    int __cdecl GetID() const override;
    bool __cdecl IsOfType(int id) const override;
    void __cdecl Cull(ViewPoint& view, const Matrix4& matrix) override;
    void __cdecl Render(Display* display, ViewPort& port, Matrix4& matrix) override;

    void __cdecl AddTarget(const Geometry* target);
    void __cdecl RemoveTarget(const Geometry* target);
    void __cdecl SetTexture(const AutoReference<Texture>& value);
    void __cdecl SetScale(float value);
    float __cdecl GetScale() const;
    void __cdecl SetColor(const Color& value);
    Color __cdecl GetColor() const;
    void __cdecl SetAmount(float value);
    void __cdecl SetFov(float vertical, float horizontal);
    void __cdecl ChangeFov(float vertical, float horizontal);
    void __cdecl ChangeFov(float value);
    void __cdecl ShowFrustum(bool show);
    void __cdecl SetNeedsUpdate(bool value);
    bool __cdecl GetNeedsUpdate() const;

protected:
    virtual void __cdecl UpdateTextureMatrix(Matrix4& output, Display* display, const Matrix4& matrix,
                                             const Camera* camera, bool flip);
    virtual void __cdecl UpdatePyramid(Matrix4 matrix);
    virtual bool __cdecl CullObject(const Sphere& sphere);
    virtual void __cdecl SetDisplayState(Display* display);
    virtual void __cdecl ClearDisplayState(Display* display);
    void __cdecl InitInstance(TextureProjector& target) const;
    void __cdecl BuildDebugFrustum();
    Matrix4 __cdecl InverseFrustum(float left, float right, float bottom, float top, float nearZ, float farZ) const;
    Matrix4 __cdecl InversePerspective(float angle, float aspect, float nearZ, float farZ) const;

    void ProjectTexture(Matrix4& output, Display* display, const Matrix4& matrix, const Camera* camera, bool flip);
    void BeginProjection(Display* display, bool lighting);
    template<class DrawTarget> void VisitTargets(Display* display, DrawTarget draw);

    struct Targets : FastDynamicArray<const Geometry*, 13> {
        Targets() = default;
        Targets(const Targets& source) { AppendChunks(source); }
        Targets& operator=(const Targets& source)
        {
            RemoveAll();
            AppendChunks(source);
            return *this;
        }
    };
    struct DebugVertex {
        Vector3 position;
        unsigned long color;
    };
    struct DebugFrustum {
        int vertexCount, indexCount;
        DebugVertex vertices[8];
        unsigned short indices[24];
    };

    AutoReference<Texture> texture;  // +0x130
    Matrix4 textureMatrix, modelView, projection;
    Targets targets;                 // +0x1f4
    Color color{1, 1, 1, 1};
    float scale = 1;
    float verticalFov = 45, horizontalFov = 45;
    float nearDistance = 0.5f, farDistance = 100;
    bool showFrustum = false;
    bool lit, flipY;
    bool needsUpdate = true;
    bool dynamic, clip;
    RenderKernel* kernel;            // +0x224
    float range = -1;
    int planeCount = 4;
    Plane planes[6];
    DebugFrustum debug;              // +0x290
    int declaration;
    Matrix4 bias, flippedBias;       // +0x34c
};
JET_LAYOUT32(sizeof(TextureProjector) == 0x3cc);

class OccludedTextureProjector : public TextureProjector {
public:
    OccludedTextureProjector(RenderKernel* kernel, bool lit, const Texture* texture, bool clip, bool dynamic,
                             bool flipY, bool flipDepth);
    OccludedTextureProjector(const OccludedTextureProjector& source);
    OccludedTextureProjector& operator=(const OccludedTextureProjector& source);
    ~OccludedTextureProjector() override;
    void __cdecl Draw(Display* display, ViewPort* port) override;
    virtual bool __cdecl Initialize(const Size& size, const PString& name);
    Texture* __cdecl GetDepthTexture() const;
    void __cdecl SetDepthTexture(Texture* value, bool update);
    void __cdecl SetProjector(const Particle* value);

protected:
    void __cdecl UpdateDepthTexture(Display* display, ViewPort* port);
    static SharedContext* sharedContext;
    static void *textureStage0, *textureStage1;
    static int numObjects, texNum;

    const Particle* projector;
    Texture* depthTexture = nullptr;
    Rect viewport{};
    bool flipDepth;
    bool updateDepth = true;
};
JET_LAYOUT32(sizeof(OccludedTextureProjector) == 0x3e8);

}
