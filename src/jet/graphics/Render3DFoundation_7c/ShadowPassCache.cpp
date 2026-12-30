#include "ShadowPass.h"
#include "ShadowScene.h"

#include <jet/RenderSystem.h>

namespace Jet {
namespace {
RenderingCacheManager& CacheManager(RenderKernel* kernel)
{
    return *reinterpret_cast<RenderingCacheManager*>(reinterpret_cast<char*>(kernel) + 0x6c);
}
}

ShadowCache* ShadowCache::shadowCache;
ShadowDarkLayer* ShadowCache::shadowLayer;
RenderKernel* ShadowCache::renderKernel;
ShadowCache::Mode ShadowCache::shadowMode;
int ShadowCache::refCount;

ShadowCache::ShadowCache(RenderKernel* kernel, ShadowDarkLayer* layer) : RenderingCache(PString("ShadowCache"), 40.0f)
{
    ShadowTypes::CheckSupport(kernel);
    if (ShadowTypes::GetVolumeShadowsAvailable(nullptr)) InitShadowOverScreen(layer);
    rendersGeometry = false;
}

ShadowCache::~ShadowCache() { DestroyShadowOverScreen(); }

void __cdecl ShadowCache::Init(RenderKernel* kernel, ShadowDarkLayer* layer)
{
    if (refCount++ != 0) return;
    shadowCache = new ShadowCache(kernel, layer);
    CacheManager(kernel).AddCache(shadowCache);
    renderKernel = kernel;
}

void __cdecl ShadowCache::Unref()
{
    if (--refCount != 0) return;
    CacheManager(renderKernel).RemoveCache(shadowCache);
    delete shadowCache;
    shadowCache = nullptr;
}

ShadowCache* __cdecl ShadowCache::GetShadowCache() { return shadowCache; }
void __cdecl ShadowCache::SetShadowMode(Mode mode) { shadowMode = mode; }
ShadowCache::Mode __cdecl ShadowCache::GetShadowMode() { return shadowMode; }
ShadowDarkLayer* __cdecl ShadowCache::GetShadowDarkLayer() const { return shadowLayer; }

void __cdecl ShadowCache::InitShadowOverScreen(ShadowDarkLayer* layer)
{
    if (shadowLayer) return;
    if (!layer) {
        if (void* storage = Alloc::New(sizeof(ShadowDarkLayer))) layer = ::new (storage) ShadowDarkLayer;
    }
    shadowLayer = layer;
}

void __cdecl ShadowCache::DestroyShadowOverScreen()
{
    if (shadowLayer) Alloc::Delete(shadowLayer);
    shadowLayer = nullptr;
}

void __cdecl ShadowCache::SetShadowDarkLayer(ShadowDarkLayer* layer)
{
    DestroyShadowOverScreen();
    InitShadowOverScreen(layer);
}

void __cdecl ShadowCache::AddToCache(Shadow* shadow)
{
    if (shadowCache) shadowCache->Add(shadow);
}

void __cdecl ShadowCache::Add(Shadow* shadow)
{
    if (count >= shadows.count) shadows.Resize(count + 10, true);
    shadows.data[count++] = shadow;
}

// Only End consumes the queue. Reset and Begin both point at the retail bare return (0x21cf0).
void __cdecl ShadowCache::Reset() {}
void __cdecl ShadowCache::Begin(Display*, ViewPort*) {}

void __cdecl ShadowCache::End(Display* display, ViewPort* view)
{
    if (shadowMode == 1 || shadowMode == 2) {
        for (int i = 0; i < count; ++i) shadows.data[i]->RenderShadowFromCache(display, *view);
        if (count) shadowLayer->RenderShadowsOverScreen(display, shadows.data[0]->GetCamera());
    } else if (shadowMode == 0 && count) {
        static bool queuedWhileDisabled;
        if (!queuedWhileDisabled) queuedWhileDisabled = true;
    }
    count = 0;
}

}
