// Run once per Win32 fixture. Only the null display's DrawUser slot is intercepted.
#define NOMINMAX
#include "UiRenderFixture.h"
#include "../debug/DebugSupport_7c/DebugTextureView.h"
#include <jet/Render2DCore.h>
#include <jet/Texture.h>

#include <cstring>

namespace {
using namespace Jet;
static_assert(sizeof(void*) == 4 && sizeof(SpriteVertex) == 24);
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

struct Image : DisplayTextureNull {
    Image(Display* display, int w, int h) : DisplayTextureNull(display) { size = {w, h}; }
    bool __cdecl Bind(unsigned unit) const override
    {
        CHECK(unit == 0 && !bound);
        if (fail) throw 1;
        bound = this;
        return DisplayTextureNull::Bind(unit);
    }
    bool fail = false;
    static inline const Image* bound;
};

struct Quad {
    const Image* image;
    SpriteVertex vertices[4];
} draws[8];
unsigned count;
unsigned long digest;

void __cdecl Capture(Display* display, int format, int primitive, int triangles, const void* vertices, int n)
{
    CHECK(Image::bound && count < 8 && format == 0x13 && primitive == 5 && triangles == 2 && n == 4);
    CHECK(!display->GetAlphaTestMode() && !display->GetAlphaBlendMode() && VCall<bool>(display, 0xa8));
    auto& draw = draws[count++];
    draw.image = Image::bound;
    Image::bound = nullptr;
    std::memcpy(draw.vertices, vertices, sizeof draw.vertices);
    digest = Crc::Calc(vertices, sizeof draw.vertices, digest);
}

void CheckQuad(unsigned i, const Image* image, Vector4 rect, float u, float v)
{
    const SpriteVertex expected[] = {
        {rect.x, rect.y, 0, ~0ul, 0, v}, {rect.z, rect.y, 0, ~0ul, u, v},
        {rect.z, rect.w, 0, ~0ul, u, 0}, {rect.x, rect.w, 0, ~0ul, 0, 0},
    };
    CHECK(i < count && draws[i].image == image && !std::memcmp(draws[i].vertices, expected, sizeof expected));
}

void Render(DebugTextureView& view, Display* display, unsigned expected)
{
    count = 0;
    VCall<void>(&view, 0x18);
    CHECK(count == expected && !Image::bound);
    CHECK(display->GetAlphaTestMode() && display->GetAlphaBlendMode() && !VCall<bool>(display, 0xa8));
}

// Only the array owns its storage after a copy. Self-assignment clears the alias before destruction.
void Copies(Texture* texture, const Image& image)
{
    struct Access : DebugTextureView { using DebugTextureView::TexInfo; };
    auto entries = [](DebugTextureView& view) -> Array<Access::TexInfo*, 128>& {
        return *reinterpret_cast<Array<Access::TexInfo*, 128>*>(reinterpret_cast<char*>(&view) + 0x3c);
    };
    DebugTextureView original;
    original.AddTexture(texture);
    DebugTextureView copy(original);
    auto& a = entries(original);
    auto& b = entries(copy);
    CHECK(b.data != a.data && b.Count() == 1 && b.Size() == 128 && b[0] == a[0]);
    CHECK(b[0]->texture == texture && b[0]->cell == 0 && texture->GetReferenceCount() == 2);
    for (unsigned i = 0; i < 128; ++i) original.AddTexture(&image);
    CHECK(&(copy = original) == &copy && b.Size() == 256 && b.Count() == 129 && b[128] == a[128]);
    CHECK(b[128]->cell == 128 && b[128]->displayTexture == &image && texture->GetReferenceCount() == 2);
    copy = copy;
    CHECK(b.IsEmpty() && b.Size() == 256 && a.Count() == 129);
}

void Exercise(RenderKernel* kernel)
{
    auto* display = kernel->GetDisplay();
    auto* manager = kernel->GetTextureManager();
    const int refs = manager->GetReferenceCount();
    Image target(display, 640, 360), wide(display, 17, 7), square(display, 13, 13), bad(display, 3, 5);
    bad.fail = true;
    display->SetRenderTarget(&target, 0);
    display->SetAlphaTestMode(true);
    display->SetAlphaBlendMode(true);
    VCall<void>(display, 0xac, false);
    auto*& table = *reinterpret_cast<void***>(display);
    void** original = table;
    void* slots[152];
    std::memcpy(slots, table, sizeof slots);
    slots[0xe0 / 4] = reinterpret_cast<void*>(&Capture);
    table = slots;

    auto* tall = new Image(display, 11, 23);
    auto* texture = new Texture(PString("debug-tall"), manager, tall, TextureAlpha{});
    Copies(texture, wide);
    CHECK(texture->GetReferenceCount() == 1);
    const PString layerName("DebugTextureView"), expiredName("debug-expired");
    LayerGroup* root;
    {
        DebugTextureView view;
        root = view.GetParent();
        CHECK(root && root->FindLayer(layerName) == &view && view.GetRenderKernel() == kernel);
        CHECK(view.GetPriority() == 10 && view.IsVisible() && (reinterpret_cast<unsigned char*>(&view)[0x20] & 2));
        auto* dll = GetModuleHandleA("DebugSupport_7c.dll");
        auto* vt = *reinterpret_cast<FARPROC**>(&view);
        CHECK(vt == reinterpret_cast<FARPROC*>(GetProcAddress(dll, "??_7DebugTextureView@Jet@@6B@")));
        CHECK(vt[6] == GetProcAddress(dll, "?Render@DebugTextureView@Jet@@UAAXXZ"));
        CHECK(dynamic_cast<DebugTextureView*>(root->FindLayer(layerName)) == &view);
        Render(view, display, 0);

        const Vector4 a{.03f, .22f, .57f, .8f}, b{-.5f, .125f, 1.75f, .625f};
        auto* pending = new Texture(PString("debug-pending"), manager);
        auto* expired = new Texture(expiredName, manager);
        view.AddTexture(texture);
        view.AddTexture(&wide, a);
        view.AddTexture(&square);
        view.AddTexture(texture, b);
        view.AddTexture(pending);
        view.AddTexture(expired);
        view.AddTexture(&wide);
        CHECK(texture->GetReferenceCount() == 3 && !expired->ReleaseReference());
        Render(view, display, 5);
        CHECK(!manager->Find(expiredName) && pending->GetReferenceCount() == 2);
        constexpr float h = 2.0f / 9.0f;
        CheckQuad(0, tall, {.875f, 0, 1, h}, 11.0f / 23, 1);
        CheckQuad(1, &wide, a, 1, 7.0f / 17);
        CheckQuad(2, &square, {.75f, 0, .875f, h}, 1, 1);
        CheckQuad(3, tall, b, 11.0f / 23, 1);
        CheckQuad(4, &wide, {.5f, 0, .625f, h}, 1, 7.0f / 17);

        view.RemoveTexture(texture);
        view.RemoveTexture(&wide);
        view.RemoveTexture(&bad);
        view.RemoveTexture(pending);
        view.RemoveTexture(&square);
        CHECK(texture->GetReferenceCount() == 2 && pending->ReleaseReference());
        view.AddTexture(&bad);
        view.AddTexture(&square);
        Render(view, display, 3);
        CheckQuad(0, tall, b, 11.0f / 23, 1);
        CheckQuad(1, &wide, a, 1, 7.0f / 17);
        CheckQuad(2, &square, {.25f, 0, .375f, h}, 1, 1);
        view.AddTexture(&wide);
        view.AddTexture(&square);
        Render(view, display, 5);
        CheckQuad(3, &wide, {0, 0, .125f, h}, 1, 7.0f / 17);
        CheckQuad(4, &square, {.875f, h, 1, 2 * h}, 1, 1);
    }
    CHECK(!root->FindLayer(layerName) && texture->GetReferenceCount() == 1);
    auto* pair = new DebugTextureView[2];
    pair[1].AddTexture(texture);
    using Delete = void*(__thiscall*)(void*, unsigned);
    auto drop = (*reinterpret_cast<Delete**>(pair))[0];
    void* block = reinterpret_cast<unsigned*>(pair) - 1;
    CHECK(drop(pair, 3) == block && !root->FindLayer(layerName));
    CHECK(texture->ReleaseReference() && manager->GetReferenceCount() == refs);
    table = original;
    display->SetRenderTarget(nullptr, 0);
}
}  // namespace

int main()
{
    UiRenderFixture fixture;
    Exercise(static_cast<Jet::RenderKernel*>(fixture.kernel));
    std::printf("DebugTextureView: 13 quads, vertex CRC %08lx; copies, removal and ownership passed\n", digest);
}
