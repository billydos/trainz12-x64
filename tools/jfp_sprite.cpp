// Win32 ordinary-name graph: sprite.txt -> ResourceDatabase -> TextureManager -> NullRender.
#include <jet/Task.h>
#include <jet/Texture.h>
#include "../src/jet/graphics/Render2DCore_7c/SpriteResource.h"
#include <windows.h>
#include <direct.h>
#include <cstdio>
#include <cstdlib>

using namespace Jet;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "sprite:%d: %s\n", __LINE__, #x); std::exit(2); } } while (0)

template<class T> static T rs(const char* name)
{
    auto p = GetProcAddress(GetModuleHandleA("RenderSystem_7c.dll"), name);
    CHECK(p);
    return reinterpret_cast<T>(p);
}

static void write(const char* name, const void* data, size_t size)
{
    FILE* f;
    CHECK(!fopen_s(&f, name, "wb"));
    CHECK(std::fwrite(data, 1, size, f) == size && !std::fclose(f));
}

static void files()
{
    CHECK(!_mkdir("sprites") && !_mkdir("sprites/ui"));
    // One uncompressed 8x4 ARGB level, avoiding any substitute or missing bitmap path.
    unsigned tile[31 + 32] = {0x4652494a, sizeof tile, 0x46544d4d, 0x4f464e49, 96, 0x108, 0, 1, 1, 1, 8, 4};
    tile[29] = 0x50414d4d;
    tile[30] = 128;
    for (unsigned i = 0; i < 32; ++i) tile[31 + i] = 0xff102000 + i;
    write("sprites/ui/atlas.texture", tile, sizeof tile);
    const char good[] = "version 1.00\r\nSprite\r\n{\r\n Texture=\"atlas.texture\"; UVI=2,1,6,2;\r\n"
        " Size=0.25,0.5; Position=0.125,0.25,3.0; Scale=2.0; AlphaTestMode=1; AlphaRef=0.75;\r\n"
        " AlphaTestFunction=\"greater\"; AlphaBlendMode=1; SrcFactor=\"srcalpha\"; DstFactor=\"invsrcalpha\";\r\n}\r\n";
    const char outside[] = "version 1.00\r\nSprite\r\n{ Texture=\"atlas.texture\"; UVI=3,1,6,2; UV=0.0,0.125,0.75,1.0; }\r\n";
    const char full[] = "version 1.00\r\nSprite\r\n{ Texture=\"atlas.texture\"; }\r\n";
    const char bad[] = "version 1.00\r\nOther\r\n{ Texture=\"atlas.texture\"; }\r\n";
    write("sprites/ui/good.sprite.txt", good, sizeof good - 1);
    write("sprites/ui/outside.sprite.txt", outside, sizeof outside - 1);
    write("sprites/ui/full.sprite.txt", full, sizeof full - 1);
    write("sprites/ui/bad.sprite.txt", bad, sizeof bad - 1);
}

struct Sprite final : SpriteInstance {
    Sprite() { DisableFixedPixelSize(); SetVisible(true); }
    using SpriteInstance::Render;
    using SpriteInstance::attr;
    using SpriteInstance::resource;
    using SpriteInstance::vertices;
};

static void exercise(RenderKernel* kernel)
{
    ResourceDatabase db(PString("sprites"), PString("."));
    auto* manager = kernel->GetTextureManager();
    auto* display = kernel->GetDisplay();
    const int base = manager->GetReferenceCount();
    // The database selects LoadTxt and appends the physical .txt suffix itself.
    const PString good("ui/good.sprite"), outside("ui/outside.sprite"), full("ui/full.sprite"),
        bad("ui/bad.sprite"), key("sprites:ui/atlas.texture");
    TextureRes::SetDelayedLoading(false);
    {
        Sprite s;
        CHECK(!s.Open(kernel, bad, &db) && s.resource && s.resource->GetStatus() == Resource::STATUS_INVALID);
        CHECK(!manager->Find(key));
        CHECK(s.Open(kernel, good, &db));
        CHECK(!s.resource->IsLocked() && s.resource->GetOwner() == &db);
        Texture* texture = s.resource->texture;
        CHECK(texture && texture == manager->Find(key) && texture->GetSize().w == 8 && texture->GetSize().h == 4);
        CHECK(s.resource->textureName == PString("ui/atlas.texture"));
        CHECK(s.GetPixelSize().w == 6 && s.GetPixelSize().h == 2 && s.GetPriority() == 3 && s.GetScale() == 2);
        CHECK(s.attr.alphaTestSet && s.attr.alphaBlendSet && s.attr.alphaReference == 0.75f);
        CHECK(s.attr.uv[0] == 0.25f && s.attr.uv[1] == 0.25f && s.attr.uv[2] == 1 && s.attr.uv[3] == 0.75f);
        std::printf("%s 8x4 uvi=2,1,6,2 test=%d blend=%d/%d\n", s.resource->textureName.Text(),
                    s.attr.alphaFunction, s.attr.srcFactor, s.attr.dstFactor);
        const int before = s.resource->GetReferenceCount();
        {
            Sprite second;
            CHECK(second.Open(kernel, good, &db) && second.resource == s.resource);
            CHECK(s.resource->GetReferenceCount() == before + 1);
        }
        CHECK(s.resource->GetReferenceCount() == before);
        display->SetAlphaTestMode(false);
        display->SetAlphaTestFunction(DFUNCTION_NEVER, 0.25f);
        display->SetAlphaBlendFunction(Src::SRC_ONE, Dst::DST_ZERO);
        Texture* current = nullptr;
        s.SetPosition(Vector2(0.125f, 0.25f), POINT_CORNER);
        s.SetVisible(false);
        s.Render(kernel, current);
        CHECK(!current);
        s.SetVisible(true);
        s.Render(kernel, current);
        CHECK(current == texture && texture->GetDisplayTexture());
        const auto bound = *rs<const DisplayTextureNull***>("?bound@DisplayTextureNull@Jet@@1PAPBV12@A");
        CHECK(bound && bound[0] == texture->GetDisplayTexture());
        Src::Factor src;
        Dst::Factor dst;
        display->GetAlphaBlendFunction(src, dst);
        CHECK(src == Src::SRC_ONE && dst == Dst::DST_ZERO && !display->GetAlphaTestMode());
        CHECK(display->GetAlphaTestFunction() == DFUNCTION_NEVER && display->GetAlphaTestReference() == 0.25f);
        const auto* v = s.vertices;
        CHECK(v[0].x == -0.125f && v[0].y == 0.75f && v[2].x == 0.375f && v[2].y == -0.25f);
        for (int i = 0; i < 4; ++i) {
            CHECK(v[i].u == s.attr.uv[i == 0 || i == 3 ? 0 : 2] && v[i].v == s.attr.uv[i < 2 ? 3 : 1]);
            std::printf("v%d xy=%g,%g uv=%g,%g color=%08lx\n", i, v[i].x, v[i].y, v[i].u, v[i].v, v[i].color);
        }
        CHECK(s.Open(kernel, outside, &db));
        CHECK(s.attr.uv[0] == 0 && s.attr.uv[1] == 0.125f && s.attr.uv[2] == 0.75f && s.attr.uv[3] == 1);
        CHECK(s.Open(kernel, full, &db) && s.GetPixelSize().w == 8 && s.GetPixelSize().h == 4);
        CHECK(s.attr.uv[0] == 0 && s.attr.uv[1] == 0 && s.attr.uv[2] == 1 && s.attr.uv[3] == 1);
        s.SetScreenSize(Size{32, 32});
        current = nullptr;
        s.Render(kernel, current);
        CHECK(current == s.resource->texture && s.vertices[2].u == 1 && s.vertices[2].v == 0);
    }
    db.Remove(bad);
    db.Remove(good);
    db.Remove(outside);
    db.Remove(full);
    CHECK(!manager->Find(key) && manager->GetReferenceCount() == base);
    std::puts("rejection, cache hit, out-of-bounds UV fallback, full UV and release");
}

int main()
{
    files();
    OS os("jfpsprite", "", nullptr, nullptr);
    os.GetOptions()->ProcessRaw("-NullRender -ResourceCaching=0");
    ResourceSystem system;
    system.Init(os.GetOptions());
    alignas(void*) unsigned char storage[0xe8]{};
    auto* kernel = rs<RenderKernel*(__thiscall*)(void*, SceneGraph*, float)>(
        "??0RenderKernel@Jet@@QAE@PAVSceneGraph@1@M@Z")(storage, nullptr, 0.0f);
    CHECK(VCall<bool>(kernel, 0x14, &os, nullptr));
    exercise(kernel);
    rs<void(__thiscall*)(RenderKernel*)>("??1RenderKernel@Jet@@UAE@XZ")(kernel);
    std::puts("complete");
}
