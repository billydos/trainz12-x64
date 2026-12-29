// Unit U9a of Render3DCore_7c: Jet::ParticleStructure. 0x140 bytes: ViewPortParticle plus the reference point list
// at +0x13c (DynamicArray<ReferencePoint, 3>).
#include <jet/Render3DCoreBounds.h>
#include <jet/Render3DCoreScene.h>

#include <new>

namespace Jet {

namespace {

// ITree<Particle>::Iterator::WalkNext with the sub-tree bound, as 0x100089d0
Particle* WalkNext(Particle* node, const Particle* endNode)
{
    if (node->_count) return node->_head;
    if (node->_next) return node->_next;
    Particle* parent = node->_parent;
    while (parent) {
        if (endNode && (parent == endNode || parent->_next == endNode)) {
            parent = nullptr;
        } else {
            if (parent->_next) return parent->_next;
            parent = parent->_parent;
        }
    }
    return nullptr;
}

// Both overloads share 0x100539c0. Return whether this walk appended anything, not whether the list is nonempty.
template <class Point>
bool CollectAttachments(const ParticleStructure& root, FastDynamicArray<Point*, 13>& points)
{
    bool found = false;
    for (Particle* node = root._head; node; node = WalkNext(node, &root)) {
        if (auto* point = dynamic_cast<Point*>(node)) {
            points.Add(point);
            found = true;
        }
    }
    return found;
}

}  // namespace

// 0xb420 ParticleStructure::ParticleStructure()
ParticleStructure::ParticleStructure() : ViewPortParticle()
{
}

// 0xb300 ParticleStructure::ParticleStructure(const ParticleStructure&)
ParticleStructure::ParticleStructure(const ParticleStructure& o) : ViewPortParticle(o)
{
    referencePoints.AppendChunks(o.referencePoints);
}

// 0xb2a0 ParticleStructure::~ParticleStructure()
ParticleStructure::~ParticleStructure()
{
    referencePoints.RemoveAll();
}

// 0xb370 ParticleStructure::operator=(const ParticleStructure&)
ParticleStructure& ParticleStructure::operator=(const ParticleStructure& o)
{
    Particle::operator=(o);
    renderFlags = o.renderFlags;
    CopyAliasesFrom(o);
    referencePoints = o.referencePoints;
    return *this;
}

// 0xb460 ParticleStructure::CreateInstance() const
Particle* ParticleStructure::CreateInstance() const
{
    ParticleStructure* instance = static_cast<ParticleStructure*>(Alloc::New(sizeof(ParticleStructure)));
    if (instance) {
        ::new (instance) ParticleStructure();
        InitInstance(*instance);
        instance->renderFlags = renderFlags;
    }
    return instance;
}

// 0x27d00 ParticleStructure::GetID() const
int ParticleStructure::GetID() const
{
    return 2;
}

// 0xb4d0 ParticleStructure::IsOfType(int) const
bool ParticleStructure::IsOfType(int id) const
{
    return id == 2 || id == 1;
}

// 0x53950 ParticleStructure::AddAttachmentPoint(AttachmentPoint*, bool)
bool ParticleStructure::AddAttachmentPoint(AttachmentPoint* point, bool matchHost)
{
    const PString& host = point->GetHostName();
    if (matchHost && host != name) {
        Particle* node = _head;
        while (node) {
            if (node->name == host) {
                node->Add(point);
                return true;
            }
            node = WalkNext(node, this);
        }
        return false;
    }
    Add(point);
    return true;
}

bool ParticleStructure::EnumerateAttachmentPoints(FastDynamicArray<AttachmentPoint*, 13>& points)
{
    return CollectAttachments(*this, points);
}

bool ParticleStructure::EnumerateAttachmentPoints(FastDynamicArray<const AttachmentPoint*, 13>& points) const
{
    return CollectAttachments(*this, points);
}

// 0xb4f0 ParticleStructure::AddReferencePoint(const ReferencePoint&)
void ParticleStructure::AddReferencePoint(const ReferencePoint& point)
{
    referencePoints.Add(point);
}

// 0xb510 ParticleStructure::GetReferencePointList()
ReferencePointList& ParticleStructure::GetReferencePointList()
{
    return referencePoints;
}

const ReferencePointList& ParticleStructure::GetReferencePointList() const
{
    return referencePoints;
}

// 0xb520 ParticleStructure::SetReferencePointList(const ReferencePointList&)
void ParticleStructure::SetReferencePointList(const ReferencePointList& list)
{
    referencePoints = list;
}

// 0x53a30: apply the inverse of the first matching frame without normalising the quaternion.
bool ParticleStructure::SetCurrentReferencePoint(const PString& name_)
{
    using namespace SolidsDetail;
    if (!name_.node) {
        SetReferenceFrame({}, {0.0f, 0.0f, 0.0f, 1.0f});
        return false;
    }
    for (auto it = referencePoints.First(); it != referencePoints.End(); ++it) {
        if (it->name != name_) continue;
        const Quaternion& q = it->orientation;
        Matrix3 r;
        BoundsDetail::QuaternionToMatrix3(r.m, &q.x);
        const float x = SubSS(-0.0f, it->position.x);
        const float y = SubSS(-0.0f, it->position.y);
        const float z = SubSS(-0.0f, it->position.z);
        // The original accumulates each row in z, y, x order.
        const Vector3 offset{
            AddSS(AddSS(MulSS(z, r.m[2]), MulSS(y, r.m[1])), MulSS(x, r.m[0])),
            AddSS(AddSS(MulSS(z, r.m[5]), MulSS(y, r.m[4])), MulSS(r.m[3], x)),
            AddSS(AddSS(MulSS(z, r.m[8]), MulSS(y, r.m[7])), MulSS(r.m[6], x))};
        SetReferenceFrame(offset, {SubSS(-0.0f, q.x), SubSS(-0.0f, q.y), SubSS(-0.0f, q.z), q.w});
        return true;
    }
    return false;
}

// 0x53cf0 ParticleStructure::InitInstance(ParticleStructure&) const
void ParticleStructure::InitInstance(ParticleStructure& instance) const
{
    Particle::InitInstance(instance);
    instance.renderFlags = renderFlags;
    instance.referencePoints.AppendChunks(referencePoints);
}

}  // namespace Jet
