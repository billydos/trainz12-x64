#include "Cursor.h"
#include <jet/Render2DCore.h>

namespace Jet::UI {

Cursor::Cursor() = default;
// The original copies the raw canvas pointer even though destruction owns it.
Cursor::Cursor(const Cursor&) = default;
Cursor& Cursor::operator=(const Cursor&) = default;
Cursor::~Cursor() { delete canvas; }

Cursor& __cdecl Cursor::operator=(const PString& value)
{
    name = value;
    return *this;
}

int __cdecl Cursor::operator==(const Cursor& other) const { return instance == other.instance; }
int __cdecl Cursor::operator!=(const Cursor& other) const { return instance != other.instance; }
__cdecl Cursor::operator bool() const { return static_cast<bool>(instance); }
__cdecl Cursor::operator PString&() { return name; }
__cdecl Cursor::operator const PString&() const { return name; }
const PString& __cdecl Cursor::GetName() const { return name; }
const ResourceReference<const CursorResource>& __cdecl Cursor::GetInstance() const { return instance; }

void __cdecl Cursor::Init(const ResourceDatabase* db, const PString& value, LayerGroup* group)
{
    name = value;
    instance.Adopt(static_cast<const CursorResource*>(db->Get(name, 0)));
    if (instance) CreateCanvas(group, false);
}

void __cdecl Cursor::Init(const ResourceReference<const CursorResource>& value, LayerGroup* group)
{
    if (instance == value) return;
    instance = value;
    CreateCanvas(group, true);
}

void Cursor::CreateCanvas(LayerGroup* group, bool replace)
{
    if (instance->Lock().code) return;
    // Only the resource overload replaces a live canvas and preserves its visibility.
    const bool visible = !replace || !canvas || canvas->IsVisible();
    const Rect area = instance->GetArea();
    if (replace) {
        delete canvas;
        canvas = nullptr;
    }
    canvas = new Canvas(group, PString("Cursor"), 20000, true);
    canvas->Create({32, 32}, area);
    if (replace) canvas->SetVisible(visible);

    const Bitmap* bitmap = instance->GetBitmap();
    const RectList::Node node{area, nullptr};
    const RectList rects(&node);
    canvas->Update(rects, rects, reinterpret_cast<unsigned long*>(bitmap->GetPtr()), bitmap->GetPitch() >> 2);
    instance->Unlock();
}

Cursor::operator const Rect() const
{
    if (instance->Lock().code) return {};
    Rect area = instance->GetArea();
    area.x = position.x;
    area.y = position.y;
    const Point offset = instance->GetOffset();
    area.x -= offset.x;
    area.y -= offset.y;
    instance->Unlock();
    return area;
}

void __cdecl Cursor::operator=(const Point& point)
{
    position = point;
    if (!canvas) return;
    Point origin = point;
    if (!instance->Lock().code) {
        const Point offset = instance->GetOffset();
        origin = {position.x - offset.x, position.y - offset.y};
        instance->Unlock();
    }
    canvas->SetPosition(origin.x, origin.y);
}

void __cdecl Cursor::SetVisible(bool visible) { if (canvas) canvas->SetVisible(visible); }
bool __cdecl Cursor::IsVisible() const { return canvas && canvas->IsVisible(); }
void __cdecl Cursor::SetScale(float scale) { if (canvas) canvas->SetScale(scale); }
void __cdecl Cursor::SetPriority(int priority) { if (canvas) canvas->SetPriority(priority); }

}  // namespace Jet::UI
