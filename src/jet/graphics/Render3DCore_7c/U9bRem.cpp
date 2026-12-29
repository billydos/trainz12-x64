// Unit U9b (wave 4): the remaining scene exports. ReferencePoint members, the Cell statistics block and the
// CellNode particle-tree operations, Portal Enter/Leave, the PhysicalPortal/Mirror cull and camera state.
//
// The Cell traversal and split helpers are local. Only the portal display bridges live in U9bBridge.cpp.
#include "SimpleRemain.h"

#include <jet/FastDynamicArray.h>
#include <jet/Geometry.h>
#include <jet/KernelStandard.h>
#include <jet/Render3DCoreBounds.h>
#include <jet/Render3DCoreCamera.h>
#include <jet/RenderSystem.h>

#include <windows.h>

#include <cstring>

// The exported `stats` pointer is the first word of a 19-word block the original walks as an array; the static
// bounds checker sees only the 4-byte pointer and warns on the deliberate indexed writes.
#pragma warning(disable : 4789)

namespace Jet {

// ---- CellNode --------------------------------------------------------------------------------------------
//
// 0x4c bytes: parent, two children, the owning cell, the split axis/value, the particle chunk list
// (FastDynamicArray<Particle*,13> at +0x18), subtree counters, cull state and the node's AABB.
class CellNode {
public:
    JET_HEAP_OBJECT
    CellNode* parent;      // +0x00
    CellNode* child[2];    // +0x04, +0x08
    Cell* cell;            // +0x0c
    float splitValue;      // +0x10
    int axis;              // +0x14  -1 for a leaf
    FastDynamicArray<Particle*, 13> particles;  // +0x18
    unsigned int unknown1c; // +0x1c
    int depth;              // +0x20
    unsigned int count;    // +0x24
    int cullState;         // +0x28
    float unknown2c;       // +0x2c
    AxisAlignedBox bounds; // +0x30
    unsigned char flags;   // +0x48
    unsigned char padding[3];

    void Append(Particle* particle)
    {
        particles.Add(particle);
        ++count;
    }
};
JET_LAYOUT32(sizeof(CellNode) == 0x4c);

namespace {

HMODULE OrigModule()
{
    static HMODULE module = [] {
        HMODULE m = GetModuleHandleA("Render3DCore_7c_orig.dll");
        return m ? m : LoadLibraryA("Render3DCore_7c_orig.dll");
    }();
    return module;
}

template <class F>
F OrigProc(const char* name)
{
    HMODULE m = OrigModule();
    F fn{};
    FARPROC raw = m ? GetProcAddress(m, name) : nullptr;
    std::memcpy(&fn, &raw, sizeof fn);
    return fn;
}

float X87Copy(float f)
{
    __asm {
        fld dword ptr f
        fstp dword ptr f
    }
    return f;
}

CellNode*& NodeOf(Particle* p)
{
    return *reinterpret_cast<CellNode**>(reinterpret_cast<char*>(p) + 0x24);
}

ParticleBoundingVolume* VolumeOf(Particle* p)
{
    return *reinterpret_cast<ParticleBoundingVolume**>(reinterpret_cast<char*>(p) + 0x4c);
}

// 0x1d760: widen a leaf node's AABB with the particle's current axis-aligned bounding box.
void GrowNodeBounds(CellNode* node, Particle* particle)
{
    const AxisAlignedBox& box = VolumeOf(particle)->GetAxisAlignedBoundingBox(true);
    if (node->count != 0) {
        node->bounds.Maximize(box);
    } else {
        node->bounds.min = {X87Copy(box.min.x), X87Copy(box.min.y), X87Copy(box.min.z)};
        node->bounds.max = {X87Copy(box.max.x), X87Copy(box.max.y), X87Copy(box.max.z)};
    }
}

void CallOnChild(ParticleBoundingVolume* volume, Particle* particle, int slot)
{
    using Fn = void(__cdecl*)(ParticleBoundingVolume*, Particle*);
    Fn* const vtable = *reinterpret_cast<Fn**>(volume);
    vtable[slot](volume, particle);
}

bool RemoveEntry(CellNode* node, Particle* particle)
{
    const auto it = node->particles.Find(particle);
    if (it == node->particles.End()) return false;
    node->particles.Remove(it);
    --node->count;
    return true;
}

// 0x1d290: try the half containing the original node's center. Only a hit there warrants the other half.
bool RemoveFromBranch(CellNode* node, Particle* particle, const Vector3& center)
{
    const bool removed = RemoveEntry(node, particle);
    if (node->axis < 0) return removed;
    const float coord = node->axis == 0 ? center.x : node->axis == 1 ? center.y : center.z;
    int first;
    if (coord < node->splitValue) first = 0;
    else if (coord > node->splitValue) first = 1;
    else return removed;  // On the split plane or unordered.
    if (!RemoveFromBranch(node->child[first], particle, center)) return removed;
    RemoveFromBranch(node->child[1 - first], particle, center);
    return true;
}

// 0x1d1c0/0x1d220: a straddling particle can also appear in ancestors and their opposite subtrees.
void RemoveFromNode(CellNode* node, Particle* particle)
{
    RemoveEntry(node, particle);
    if (!node->parent) return;
    const Vector3 center = node->bounds.GetCenter();
    while (CellNode* parent = node->parent) {
        RemoveEntry(parent, particle);
        CellNode* sibling = parent->child[0] == node ? parent->child[1] : parent->child[0];
        RemoveFromBranch(sibling, particle, center);
        node = parent;
    }
}

// 0x1d850: removal can shrink a leaf's bounds, never expand them past its old limits.
void RebuildNodeBounds(CellNode* node)
{
    static Profile::Info info = {"CellNode::CalculateExtents",
                                 "C:/src/trainz/candidate/ts12_sp1/Jet/Src/Jet/Render3DCore/CellNode.cpp",
                                 0, 0, -1, 0x80000000, 0, 0};
    Profile profile(&info);
    auto it = node->particles.First();
    if (it == node->particles.End()) {
        // The original dereferences an empty list after the final detach.
        node->bounds.Zero();
    } else {
        AxisAlignedBox bounds = VolumeOf(*it)->GetAxisAlignedBoundingBox(true);
        while (++it != node->particles.End()) bounds.Maximize(VolumeOf(*it)->GetAxisAlignedBoundingBox(true));
        bounds.Minimize(node->bounds);
        node->bounds = bounds;
    }
    node->flags |= 1;
}

// Cell clips AABBs against six inward-facing planes, testing the farthest corner first. Once any
// plane cuts the box, the second corner cannot change the result unless another plane excludes it.
struct PlaneCorners {
    bool x, y, z;

    float Project(const AxisAlignedBox& box, const Vector3& normal, bool farthest) const
    {
        const float px = normal.x * (x == farthest ? box.max.x : box.min.x);
        const float py = normal.y * (y == farthest ? box.max.y : box.min.y);
        const float pz = normal.z * (z == farthest ? box.max.z : box.min.z);
        return (px + py) + pz;
    }
};

enum NodeVisibility { Outside = 1, Inside = 2, Partial = 3 };

NodeVisibility Classify(const AxisAlignedBox& box, const Plane* planes, const PlaneCorners* corners, unsigned* stats)
{
    bool partial = false;
    for (int i = 0; i < 6; ++i) {
        const Plane& p = planes[i];
        ++stats[Cell::STAT_CULL_PLANE_TESTS];
        if (p.d > corners[i].Project(box, p.normal, true)) return Outside;
        if (partial) {
            ++stats[Cell::STAT_CULL_PARTIAL];
        } else {
            ++stats[Cell::STAT_CULL_PLANE_TESTS];
            partial = p.d > corners[i].Project(box, p.normal, false);
        }
    }
    return partial ? Partial : Inside;
}

float& Coordinate(Vector3& v, int axis)
{
    return axis == 0 ? v.x : axis == 1 ? v.y : v.z;
}

float Coordinate(const Vector3& v, int axis)
{
    return axis == 0 ? v.x : axis == 1 ? v.y : v.z;
}

Vector3 NearCenter(const Camera& camera)
{
    const Vector3& p = camera.GetPosition();
    const float* z = camera.GetCachedOrientation().m + 6;
    const float nearDistance = camera.GetNearClipDistance();
    return {p.x - z[0] * nearDistance, p.y - z[1] * nearDistance, p.z - z[2] * nearDistance};
}

// 0x1cef0: restore the parent's partition before splitting a leaf whose bounds were tightened.
void SplitNode(CellNode& n, unsigned* stats)
{
    ++stats[Cell::STAT_CULL_SPLITS];
    if (n.flags & 1) {
        if (CellNode* parent = n.parent) {
            n.bounds = parent->bounds;
            Coordinate(parent->child[0] == &n ? n.bounds.max : n.bounds.min, parent->axis) = X87Copy(parent->splitValue);
        }
        n.flags &= ~1;
    }
    const Vector3& lo = n.bounds.min;
    const Vector3& hi = n.bounds.max;
    const float dx = hi.x - lo.x, dy = hi.y - lo.y, dz = hi.z - lo.z;
    n.axis = dx > dy ? (dx > dz ? 0 : 2) : (dy > dz ? 1 : 2);
    n.splitValue = (Coordinate(hi, n.axis) + Coordinate(lo, n.axis)) * 0.5f;
    for (int i = 0; i < 2; ++i) {
        auto* child = n.child[i] = new CellNode{};
        child->parent = &n;
        child->cell = n.cell;
        child->axis = -1;
        child->depth = n.depth + 1;
        child->cullState = Partial;
        child->bounds = n.bounds;
        Coordinate(i ? child->bounds.min : child->bounds.max, n.axis) = X87Copy(n.splitValue);
    }
    stats[Cell::STAT_TOTAL_PARTICLES] += 2;
}

// A point has a single owner in a half-open partition, but a touching box belongs to both lists.
void Distribute(CellNode& n, Particle* particle)
{
    const AxisAlignedBox& box = VolumeOf(particle)->GetAxisAlignedBoundingBox(true);
    const Vector3& p = particle->GetPosition();
    const Vector3& lo = n.bounds.min;
    const Vector3& hi = n.bounds.max;
    if (p.x >= lo.x && p.x < hi.x && p.y >= lo.y && p.y < hi.y && p.z >= lo.z && p.z < hi.z)
        NodeOf(particle) = n.child[n.splitValue > Coordinate(p, n.axis) ? 0 : 1];
    if (n.splitValue > Coordinate(box.max, n.axis)) {
        n.child[0]->Append(particle);
    } else {
        if (!(Coordinate(box.min, n.axis) > n.splitValue)) n.child[0]->Append(particle);
        n.child[1]->Append(particle);
    }
}

// 0x1d350: visited particles still need redistribution when a leaf becomes a branch.
void CullParticles(CellNode& n, ViewPoint& view, const Matrix4& matrix, bool unchecked, unsigned* stats)
{
    stats[Cell::STAT_CULL_PARTICLES] += n.count;
    ++stats[unchecked ? Cell::STAT_CULL_UNCHECKED : Cell::STAT_CULL_CHECKED];
    auto submit = [&](Particle* particle) {
        Matrix4 modelView;
        particle->GetModelView(modelView, matrix);
        particle->Cull(view, modelView);
        particle->SetVisited();
    };
    if (unchecked) {
        // The fast path publishes its totals only after all virtual callbacks for this node.
        unsigned visited = 0;
        for (auto it = n.particles.First(); it != n.particles.End(); ++it) {
            if ((*it)->IsVisited()) ++visited;
            else submit(*it);
        }
        stats[Cell::STAT_CULL_VISITED] += visited;
        stats[Cell::STAT_CULL_VISIBLE] += n.count - visited;
        return;
    }
    const bool distribute = n.axis >= 0;
    for (auto it = n.particles.First(); it != n.particles.End(); ++it) {
        Particle* particle = *it;
        if (particle->IsVisited()) {
            ++stats[Cell::STAT_CULL_VISITED];
        } else {
            ++stats[Cell::STAT_CULL_TESTED];
            if (particle->CheckVisible(view)) {
                ++stats[Cell::STAT_CULL_VISIBLE];
                submit(particle);
            } else {
                ++stats[Cell::STAT_CULL_REJECTED];
            }
        }
        if (distribute) Distribute(n, particle);
    }
    if (distribute) {
        n.particles.RemoveAll();
        n.count = 0;
    }
}

RenderingCacheManager* CacheManagerOf(ViewPort& port)
{
    RenderKernel* const kernel = *reinterpret_cast<RenderKernel**>(reinterpret_cast<char*>(&port) + 0x18);
    return reinterpret_cast<RenderingCacheManager*>(reinterpret_cast<char*>(kernel) + 0x6c);
}

void IdentityMatrix(Matrix4& m)
{
    for (int i = 0; i < 16; ++i) m.m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}

}  // namespace

// ---- Cell statistics -------------------------------------------------------------------------------------
//
// The original exports `stats` as a data symbol and treats the 19 words that follow it as one contiguous block;
// index 0 is the live-particle counter, 1/2 the cell counters, 3..18 the cull statistics. The block must be
// contiguous, so both parts live in one ordered section.
#pragma data_seg(".data$r3dcstats")
unsigned int* Cell::stats = nullptr;
unsigned int g_cellStats[18] = {};
#pragma data_seg()

unsigned int __cdecl Cell::GetStat(Stats stat)
{
    return reinterpret_cast<unsigned int*>(&stats)[stat];
}

const unsigned int* __cdecl Cell::GetStats()
{
    return reinterpret_cast<const unsigned int*>(&stats);
}

void __cdecl Cell::Reset()
{
    unsigned int* const block = reinterpret_cast<unsigned int*>(&stats);
    for (int i = 3; i < static_cast<int>(STAT_COUNT); ++i) block[i] = 0;
}

void __cdecl Cell::ResetAll()
{
    unsigned int* const block = reinterpret_cast<unsigned int*>(&stats);
    for (int i = 0; i < static_cast<int>(STAT_COUNT); ++i) block[i] = 0;
}

// ---- Cell particle-tree operations -----------------------------------------------------------------------

CellNode* __cdecl Cell::InsertParticle(Particle* particle)
{
    CellNode* const node = this->node;
    CallOnChild(VolumeOf(particle), particle, 6);  // OnChildAdded (slot 6)
    if (node->axis < 0) GrowNodeBounds(node, particle);
    node->Append(particle);
    ++particleCount;
    ++reinterpret_cast<unsigned int*>(&stats)[0];
    return node;
}

void __cdecl Cell::RemoveParticle(Particle* particle, CellNode* node)
{
    RemoveFromNode(node, particle);
    CallOnChild(VolumeOf(particle), particle, 5);  // OnChildRemoved (slot 5)
    if (this->node->axis < 0) RebuildNodeBounds(this->node);
    --particleCount;
    --reinterpret_cast<unsigned int*>(&stats)[0];
}

void __cdecl Cell::Add(Particle* particle)
{
    if (NodeOf(particle)) {
        Cell* const oldCell = NodeOf(particle)->cell;
        if (oldCell == this) return;
        oldCell->RemoveParticle(particle, NodeOf(particle));
    }
    if (particle) NodeOf(particle) = InsertParticle(particle);
    else NodeOf(particle) = nullptr;
}

bool __cdecl Cell::Remove(Particle* particle)
{
    Cell* owner = nullptr;
    CellNode* const node = NodeOf(particle);
    if (node) {
        owner = node->cell;
        if (owner) RemoveParticle(particle, node);
    }
    NodeOf(particle) = nullptr;
    return owner == this;
}

CellNode* __cdecl Cell::ObjectMoved(Particle* particle, CellNode* oldNode)
{
    CallOnChild(VolumeOf(particle), particle, 5);  // OnChildRemoved (slot 5)
    if (this->node->axis < 0) GrowNodeBounds(this->node, particle);
    if (oldNode != this->node) {
        RemoveFromNode(oldNode, particle);
        this->node->Append(particle);
    }
    return this->node;
}

// 0x1ce50: a full traversal queue wraps at the read position. Preserve breadth-first order on growth.
void Cell::NodeQueue::Push(CellNode* item)
{
    if (count == capacity) {
        capacity += 128;
        auto** next = static_cast<CellNode**>(Alloc::New(capacity * sizeof(CellNode*)));
        if (count) {
            std::memcpy(next, data + read, (count - read) * sizeof(CellNode*));
            std::memcpy(next + count - read, data, read * sizeof(CellNode*));
            Alloc::Delete(data);
        }
        data = next;
        read = 0;
        write = count;
    }
    data[write] = item;
    if (++write == capacity) write = 0;
    ++count;
}

CellNode* Cell::NodeQueue::Pop()
{
    if (!count) return nullptr;
    CellNode* result = data[read];
    if (++read == capacity) read = 0;
    --count;
    return result;
}

void Cell::NodeQueue::PushChildren(CellNode* parent, const Vector3& eye)
{
    const int first = parent->splitValue > Coordinate(eye, parent->axis) ? 1 : 0;
    Push(parent->child[first]);
    Push(parent->child[1 - first]);
}

// 0x1c8e0: the fully visible subtree drains its own queue before the outer cull resumes.
void __cdecl Cell::AddAllToVisible(CellNode* current, ViewPoint& view, const Matrix4& m, int)
{
    const Vector3 eye = NearCenter(*view.camera);
    NodeQueue queue;
    for (; current; current = queue.Pop()) {
        if (current->count)
            CullParticles(*current, view, m, DebugAccess::portalState, reinterpret_cast<unsigned*>(&stats));
        if (current->axis >= 0) queue.PushChildren(current, eye);
    }
}

// 0x1c040: partial trees share the cell's persistent ring. Do not visit newly split children this pass.
void __cdecl Cell::Cull(ViewPoint& view, const Matrix4& m)
{
    static Profile::Info info = {"Cell::Cull", "C:/src/trainz/candidate/ts12_sp1/Jet/Src/Jet/Render3DCore/Cell.cpp",
                                 0, 0, -1, 0x80000000, 0, 0};
    Profile profile(&info);
    view.Add(this, m);
    const Plane* planes = view.camera->GetFrustum();
    const Vector3 eye = NearCenter(*view.camera);
    PlaneCorners corners[6];
    for (int i = 0; i < 6; ++i) {
        const Vector3& normal = planes[i].normal;
        corners[i] = {normal.x >= 0, normal.y >= 0, normal.z >= 0};
    }
    auto* counters = reinterpret_cast<unsigned*>(&stats);
    for (CellNode* n = node; n; n = ring.Pop()) {
        ++counters[STAT_CULL_NODES];
        if (n->axis < 0 && !n->count) continue;
        n->cullState = Classify(n->bounds, planes, corners, counters);
        if (n->cullState == Outside) continue;
        if (n->cullState == Inside) {
            AddAllToVisible(n, view, m, 0);
            continue;
        }
        const bool leaf = n->axis < 0;
        if (leaf && n->count > 20) {
            if (n->depth < 18 && counters[STAT_CULL_SPLITS] < 30) SplitNode(*n, counters);
        } else if (leaf && !(n->flags & 1)) {
            RebuildNodeBounds(n);
        }
        if (n->count) CullParticles(*n, view, m, false, counters);
        if (!leaf) ring.PushChildren(n, eye);
    }
}

// ---- Portal Enter/Leave ----------------------------------------------------------------------------------

void __cdecl Portal::Enter(Display* display, ViewPort& port, Matrix4&, unsigned int, unsigned int)
{
    ++enterCount;
    CacheManagerOf(port)->Enter(display, &port, GetStencil());
}

void __cdecl Portal::Leave(Display* display, ViewPort& port, Matrix4&, unsigned int, unsigned int)
{
    --enterCount;
    CacheManagerOf(port)->Leave(display, &port, GetStencil());
}

// ---- PhysicalPortal camera/cull state --------------------------------------------------------------------

// 0x182a0: Camera(const Camera& source, const Vector3* position, const Matrix4& warp), an exported constructor
// that U8 has not moved yet. Call it through the original so the import table stays free of names we export.
Camera* BuildWarpedCamera(void* memory, Camera* source, const Vector3* position, const Matrix4& warp)
{
    using Fn = Camera*(__thiscall*)(void*, const Camera*, const Vector3*, const Matrix4*);
    static Fn fn = OrigProc<Fn>("??0Camera@Jet@@QAE@ABV01@PBVVector3@1@ABVMatrix4@1@@Z");
    return fn(memory, source, position, &warp);
}

bool __cdecl PhysicalPortal::IsBackfacing(const Camera* camera) const
{
    Matrix4 view;
    std::memset(&view, 0, sizeof view);
    view.m[0] = view.m[5] = view.m[10] = view.m[15] = 1.0f;
    Matrix4 model;
    this->GetModelView(model, view);

    const Vector3& portalPos = GetPosition();
    const Vector3& cameraPos = *reinterpret_cast<const Vector3*>(reinterpret_cast<const char*>(camera) + 0x2c);

    const float f2 = BoundsDetail::SubSS(BoundsDetail::MulSS(BoundsDetail::AddSS(model.m[8], model.m[0]), 0.0f),
                                         BoundsDetail::MulSS(model.m[4], 1.0f));
    const float f3 = BoundsDetail::SubSS(BoundsDetail::MulSS(BoundsDetail::AddSS(model.m[9], model.m[1]), 0.0f),
                                         BoundsDetail::MulSS(model.m[5], 1.0f));
    const float f4 = BoundsDetail::SubSS(BoundsDetail::MulSS(BoundsDetail::AddSS(model.m[10], model.m[2]), 0.0f),
                                         BoundsDetail::MulSS(model.m[6], 1.0f));
    const float dz = BoundsDetail::MulSS(BoundsDetail::SubSS(cameraPos.z, portalPos.z), f4);
    const float dy = BoundsDetail::MulSS(BoundsDetail::SubSS(cameraPos.y, portalPos.y), f3);
    const float dx = BoundsDetail::MulSS(BoundsDetail::SubSS(cameraPos.x, portalPos.x), f2);
    const float dot = BoundsDetail::AddSS(BoundsDetail::AddSS(dz, dy), dx);
    return dot < 0.0f;
}

void __cdecl PhysicalPortal::Cull(ViewPoint& view, const Matrix4& m)
{
    if (nonReenterant) {
        const unsigned long stamp = ViewPort::GetTraversalNumber();
        if (traversalStamp == stamp) return;
        traversalStamp = stamp;
    }
    const Camera* const camera = *reinterpret_cast<Camera* const*>(reinterpret_cast<char*>(&view) + 4);
    if (!IsBackfacing(camera)) {
        view.AddPortal(this, m, 0);
        Particle::Cull(view, m);
    }
}

Camera* __cdecl PhysicalPortal::CreateCamera(Camera* camera, const Vector3* position, void* data,
                                             Matrix4& warp) const
{
    IdentityMatrix(warp);
    const CellNode* const ownNode = *reinterpret_cast<CellNode* const*>(reinterpret_cast<const char*>(this) + 0x24);
    const Cell* const source = ownNode ? ownNode->cell : nullptr;
    if (source) {
        const Vector3& p = *reinterpret_cast<const Vector3*>(reinterpret_cast<const char*>(source) + 0x2c);
        const float y0 = BoundsDetail::MulSS(p.y, 0.0f);
        const float x0 = BoundsDetail::MulSS(p.x, 0.0f);
        const float z0 = BoundsDetail::MulSS(p.z, 0.0f);
        warp.m[12] = BoundsDetail::AddSS(BoundsDetail::AddSS(p.x, z0), y0);
        warp.m[13] = BoundsDetail::AddSS(BoundsDetail::AddSS(p.y, x0), z0);
        warp.m[14] = BoundsDetail::AddSS(BoundsDetail::AddSS(p.z, x0), y0);
    }
    const Vector3& d = *reinterpret_cast<const Vector3*>(reinterpret_cast<const char*>(destination) + 0x2c);
    const float nx = BoundsDetail::SubSS(-0.0f, d.x);
    const float ny = BoundsDetail::SubSS(-0.0f, d.y);
    const float nz = BoundsDetail::SubSS(-0.0f, d.z);
    const float ny0 = BoundsDetail::MulSS(ny, 0.0f);
    const float nx0 = BoundsDetail::MulSS(nx, 0.0f);
    const float nz0 = BoundsDetail::MulSS(nz, 0.0f);
    // the original adds the z term before the y term
    warp.m[12] = BoundsDetail::AddSS(BoundsDetail::AddSS(BoundsDetail::AddSS(nx, nz0), ny0), warp.m[12]);
    warp.m[13] = BoundsDetail::AddSS(BoundsDetail::AddSS(BoundsDetail::AddSS(ny, nx0), nz0), warp.m[13]);
    warp.m[14] = BoundsDetail::AddSS(BoundsDetail::AddSS(BoundsDetail::AddSS(nz, nx0), ny0), warp.m[14]);
    if (!data) return nullptr;
    return BuildWarpedCamera(data, camera, position, warp);
}

// ---- VirtualPortal / Mirror state ------------------------------------------------------------------------

VirtualPortal::VirtualPortal(Cell* destinationCell, const Vector2& portalSize)
    : PhysicalPortal(destinationCell, portalSize), warpMatrix()
{
    IdentityMatrix(warpMatrix);
}

VirtualPortal::VirtualPortal(const VirtualPortal& o)
    : PhysicalPortal(o), warpMatrix(o.warpMatrix), reference(o.reference)
{
}

VirtualPortal::~VirtualPortal() {}

VirtualPortal& VirtualPortal::operator=(const VirtualPortal& o)
{
    PhysicalPortal::operator=(o);
    warpMatrix = o.warpMatrix;
    reference = o.reference;
    return *this;
}

int __cdecl VirtualPortal::GetID() const
{
    return 15;
}

bool __cdecl VirtualPortal::IsOfType(int id) const
{
    return id == 15 || id == 14 || id == 13 || id == 1;
}

Particle* __cdecl VirtualPortal::GetReference()
{
    return reference;
}

const Particle* __cdecl VirtualPortal::GetReference() const
{
    return reference;
}

void __cdecl VirtualPortal::SetReference(Particle* value)
{
    reference = value;
}

void __cdecl VirtualPortal::SetWarpMatrix(const Matrix4& warp)
{
    warpMatrix = warp;
}

Mirror::Mirror(Cell* destinationCell, const Vector2& portalSize) : VirtualPortal(destinationCell, portalSize) {}

Mirror::Mirror(const Mirror& o) : VirtualPortal(o) {}

Mirror::~Mirror() {}

Mirror& Mirror::operator=(const Mirror& o)
{
    VirtualPortal::operator=(o);
    return *this;
}

int __cdecl Mirror::GetID() const
{
    return 16;
}

bool __cdecl Mirror::IsOfType(int id) const
{
    return id == 16 || id == 15 || id == 14 || id == 13 || id == 1;
}

// 0x73920 / 0x79e0: the original's shared empty SetReference and "return 0" GetReference
void __cdecl Mirror::SetReference(Particle*) {}
Particle* __cdecl Mirror::GetReference()
{
    return nullptr;
}
const Particle* __cdecl Mirror::GetReference() const
{
    return nullptr;
}

void __cdecl Mirror::Cull(ViewPoint& view, const Matrix4& m)
{
    const Camera* const camera = *reinterpret_cast<Camera* const*>(reinterpret_cast<char*>(&view) + 4);
    if (!IsBackfacing(camera)) {
        view.AddPortal(this, m, 1);
        Particle::Cull(view, m);
    }
}

// ---- Corona's shared cache -------------------------------------------------------------------------------

ParticleFXCache* Corona::cache = nullptr;

}  // namespace Jet

// ---- ReferencePoint --------------------------------------------------------------------------------------
//
// The class body is U9a's header and its members are inline there. The exports are emitted as a helper class
// whose member names are unique (the .def aliases the original names onto them), so the original's
// uninitialised default constructor and its x87 member copies are preserved exactly.

namespace Jet {

namespace {

PStringCache* StringCache()
{
    return PString::Cache();
}

void DestroyName(PString& name)
{
    PStringCache* const cache = StringCache();
    if (name.node && cache) cache->Destroy(name.node);
}

void CopyName(PString& dst, const PString* src)
{
    DestroyName(dst);
    PStringCache* const cache = StringCache();
    if (src->node && cache) {
        cache->Lock();
        ++src->node->refs;
        ++cache->liveRefs;
        cache->Unlock();
    }
    dst.node = src->node;
}

}  // namespace

// Unique member names: the .def fragment maps the original ReferencePoint exports onto them.
struct U9bRemRefPoint {
    void __thiscall DefaultCtor();
    void __thiscall FullCtor(const PString& name, const Vector3& position, const Quaternion& orientation);
    void __thiscall CopyCtor(const ReferencePoint& source);
    ReferencePoint* __thiscall Assign(const ReferencePoint& source);
    void __thiscall Dtor();

    static PString* __cdecl GetName(ReferencePoint* self);
    static Vector3* __cdecl GetPosition(ReferencePoint* self);
    static Quaternion* __cdecl GetOrientation(ReferencePoint* self);
    static void __cdecl SetName(ReferencePoint* self, const PString& name);
    static void __cdecl SetPosition(ReferencePoint* self, const Vector3& position);
    static void __cdecl SetOrientation(ReferencePoint* self, const Quaternion& orientation);
};

void __thiscall U9bRemRefPoint::DefaultCtor()
{
    // the original clears only the name; position/orientation stay uninitialised
    reinterpret_cast<ReferencePoint*>(this)->name.node = nullptr;
}

void __thiscall U9bRemRefPoint::FullCtor(const PString& name, const Vector3& position,
                                         const Quaternion& orientation)
{
    ReferencePoint* const self = reinterpret_cast<ReferencePoint*>(this);
    self->name.node = nullptr;
    CopyName(self->name, &name);
    const float* const p = reinterpret_cast<const float*>(&position);
    const float* const q = reinterpret_cast<const float*>(&orientation);
    self->position.x = X87Copy(p[0]);
    self->position.y = X87Copy(p[1]);
    self->position.z = X87Copy(p[2]);
    self->orientation.x = X87Copy(q[0]);
    self->orientation.y = X87Copy(q[1]);
    self->orientation.z = X87Copy(q[2]);
    self->orientation.w = X87Copy(q[3]);
}

void __thiscall U9bRemRefPoint::CopyCtor(const ReferencePoint& source)
{
    ReferencePoint* const self = reinterpret_cast<ReferencePoint*>(this);
    // a constructor: the destination name is uninitialised and must not be released
    PStringCache* const cache = StringCache();
    if (source.name.node && cache) {
        cache->Lock();
        ++source.name.node->refs;
        ++cache->liveRefs;
        cache->Unlock();
    }
    self->name.node = source.name.node;
    self->position.x = source.position.x;
    self->position.y = source.position.y;
    self->position.z = source.position.z;
    self->orientation.x = X87Copy(source.orientation.x);
    self->orientation.y = X87Copy(source.orientation.y);
    self->orientation.z = X87Copy(source.orientation.z);
    self->orientation.w = X87Copy(source.orientation.w);
}

ReferencePoint* __thiscall U9bRemRefPoint::Assign(const ReferencePoint& source)
{
    ReferencePoint* const self = reinterpret_cast<ReferencePoint*>(this);
    DestroyName(self->name);
    PStringCache* const cache = StringCache();
    if (source.name.node && cache) {
        cache->Lock();
        ++source.name.node->refs;
        ++cache->liveRefs;
        cache->Unlock();
    }
    self->name.node = source.name.node;
    self->position.x = X87Copy(source.position.x);
    self->position.y = X87Copy(source.position.y);
    self->position.z = X87Copy(source.position.z);
    self->orientation.x = X87Copy(source.orientation.x);
    self->orientation.y = X87Copy(source.orientation.y);
    self->orientation.z = X87Copy(source.orientation.z);
    self->orientation.w = X87Copy(source.orientation.w);
    return self;
}

void __thiscall U9bRemRefPoint::Dtor()
{
    DestroyName(reinterpret_cast<ReferencePoint*>(this)->name);
}

PString* __cdecl U9bRemRefPoint::GetName(ReferencePoint* self)
{
    return &self->name;
}

Vector3* __cdecl U9bRemRefPoint::GetPosition(ReferencePoint* self)
{
    return &self->position;
}

Quaternion* __cdecl U9bRemRefPoint::GetOrientation(ReferencePoint* self)
{
    return &self->orientation;
}

void __cdecl U9bRemRefPoint::SetName(ReferencePoint* self, const PString& name)
{
    CopyName(self->name, &name);
}

void __cdecl U9bRemRefPoint::SetPosition(ReferencePoint* self, const Vector3& position)
{
    const float* const p = reinterpret_cast<const float*>(&position);
    self->position.x = X87Copy(p[0]);
    self->position.y = X87Copy(p[1]);
    self->position.z = X87Copy(p[2]);
}

void __cdecl U9bRemRefPoint::SetOrientation(ReferencePoint* self, const Quaternion& orientation)
{
    const float* const q = reinterpret_cast<const float*>(&orientation);
    self->orientation.x = X87Copy(q[0]);
    self->orientation.y = X87Copy(q[1]);
    self->orientation.z = X87Copy(q[2]);
    self->orientation.w = X87Copy(q[3]);
}

}  // namespace Jet
