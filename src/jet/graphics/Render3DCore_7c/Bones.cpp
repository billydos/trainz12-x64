// Unit U9b2 of Render3DCore_7c: BoneModifier, BoneBlender and SkeletonModifier.
//
// The skeleton owns its blenders across particle switches. The host list and each bone's priority list
// share the modifiers, including derived modifiers supplied by other modules.
#include <jet/Render3DCoreBones.h>

#include <windows.h>

#include <new>

namespace Jet {

namespace {

Profile::Info blendInfo = {"BoneBlender::UpdateBoneModifiers",
                           "C:/src/trainz/candidate/ts12_sp1/Jet/Src/Jet/Render3DCore/BoneBlender.cpp",
                           0, 0, -1, 0x80000000, 0, 0};

// InsertBefore/Add stops before the first entry of equal or higher priority (FCOMIP: insert when existing >= new);
// InsertAfter stops before the first entry of strictly higher priority (JA: existing > new), so it goes after its
// equals. A NaN on either side makes the comparison unordered and the scan continues to the end (FCOMIP leaves CF=1
// and the JNC/JA branches fall through), so the loop is written as the original's negated condition.
void InsertSorted(FastDynamicArray<BoneModifier*>& modifiers, BoneModifier* modifier)
{
    FastDynamicArray<BoneModifier*>::Iterator it = modifiers.First();
    const float priority = modifier->GetPriority();
    while (it != modifiers.End() && !((*it)->GetPriority() >= priority)) ++it;
    modifiers.InsertBefore(it, modifier);
}

void InsertAfterEqual(FastDynamicArray<BoneModifier*>& modifiers, BoneModifier* modifier)
{
    FastDynamicArray<BoneModifier*>::Iterator it = modifiers.First();
    const float priority = modifier->GetPriority();
    while (it != modifiers.End() && !((*it)->GetPriority() > priority)) ++it;
    modifiers.InsertBefore(it, modifier);
}

// The anchor may affect only a subset of the bones. In its absence use the first (before) or last
// (after) entry at or above the requested priority, not the end of the list.
bool InsertRelative(FastDynamicArray<BoneModifier*>& list, BoneModifier* m, const BoneModifier* anchor, bool after)
{
    const float priority = m->GetPriority();
    if (priority != anchor->GetPriority()) return false;
    auto pos = list.End();
    for (auto it = list.First(); it != list.End(); ++it) {
        if (*it == anchor) {
            pos = it;
            break;
        }
        if (after || pos == list.End()) {
            const float requested = m->GetPriority();
            if ((*it)->GetPriority() >= requested) pos = it;
        }
    }
    if (after && pos != list.End()) ++pos;
    list.InsertBefore(pos, m);
    return true;
}

// Depth first, excluding the root. Non-bone particles can still have bone descendants.
template <class Visit>
void ForEachBone(Particle* root, Visit visit)
{
    Particle* child = root ? root->_head : nullptr;
    while (child) {
        const PString& name = child->GetName();
        const char* text = name.Text();
        if (text && text[0] == 'b' && text[1] == '.') visit(child, name);
        if (child->_head) {
            child = child->_head;
        } else {
            while (child != root && !child->_next) child = child->_parent;
            if (child == root) break;
            child = child->_next;
        }
    }
}

// ModifierList::modifierListLock is a data export of RenderSystem_7c; the shared header cannot mark it dllimport
// (RenderSystem defines it itself), so the address comes from the loaded module as the project does for other data.
CriticalSection* ModifierLock()
{
    static CriticalSection* lock = [] {
        HMODULE rs = GetModuleHandleA("RenderSystem_7c.dll");
        return rs ? reinterpret_cast<CriticalSection*>(
                        GetProcAddress(rs, "?modifierListLock@ModifierList@Jet@@1VCriticalSection@2@A"))
                  : nullptr;
    }();
    return lock;
}

PString g_nullBoneString;

}  // namespace

// ---- BoneModifier ---------------------------------------------------------------------------------------------

PString& BoneModifier::nullString = g_nullBoneString;

BoneModifier::BoneModifier() : Modifier(), updateFlags(0) {}

BoneModifier::BoneModifier(const PString& name, float priority, const PString& rootBone_, unsigned long flags)
    : Modifier(name, priority), rootBone(rootBone_), updateFlags(flags)
{
}

BoneModifier::BoneModifier(ModifierHost* host, const PString& name, float priority, const PString& rootBone_,
                           unsigned long flags)
    : Modifier(host, name, priority), rootBone(rootBone_), updateFlags(flags)
{
}

BoneModifier::BoneModifier(RenderKernel* kernel, const PString& name, float priority, const PString& rootBone_,
                           unsigned long flags)
    : Modifier(kernel, name, priority), rootBone(rootBone_), updateFlags(flags)
{
}

BoneModifier::BoneModifier(const BoneModifier& o) : Modifier(o), rootBone(o.rootBone), updateFlags(o.updateFlags) {}

BoneModifier::~BoneModifier() {}

BoneModifier& BoneModifier::operator=(const BoneModifier& o)
{
    Modifier::operator=(o);
    rootBone = o.rootBone;
    updateFlags = o.updateFlags;
    return *this;
}

Modifier::Result __cdecl BoneModifier::Update(float) { return 0; }

// The base vtable slot is the original's shared stub: it leaves the (caller-provided) list untouched.
void __cdecl BoneModifier::EnumerateBones(DynamicArray<PString, 13, Less<PString, PString>>&) const {}

SkeletonModifier* __cdecl BoneModifier::GetSkeleton() { return dynamic_cast<SkeletonModifier*>(GetHost()); }

PString __cdecl BoneModifier::GetRootBone() const { return rootBone; }

void __cdecl BoneModifier::SetRootBone(const PString& rootBone_) { rootBone = rootBone_; }

float __cdecl BoneModifier::GetInfluence(const PString&) const { return 0.0f; }

float __cdecl BoneModifier::GetInfluenceLimit(const PString&) const { return 0.0f; }

float __cdecl BoneModifier::GetInfluenceInTime(const PString&) const { return 0.0f; }

float __cdecl BoneModifier::GetInfluenceOutTime(const PString&) const { return 0.0f; }

void __cdecl BoneModifier::SetInfluence(const PString&, float) {}

void __cdecl BoneModifier::SetInfluenceLimit(const PString&, float) {}

void __cdecl BoneModifier::SetInfluenceInTime(const PString&, float) {}

void __cdecl BoneModifier::SetInfluenceOutTime(const PString&, float) {}

bool __cdecl BoneModifier::GetUpdateFlag(unsigned long flag) const { return (updateFlags & flag) == flag; }

void __cdecl BoneModifier::SetUpdateFlag(unsigned long flag, bool set)
{
    if (set)
        updateFlags |= flag;
    else
        updateFlags &= ~flag;
}

void __cdecl BoneModifier::UpdateBone(const PString&, Particle*, float, bool, float) {}

// ---- BoneBlender ----------------------------------------------------------------------------------------------

BoneBlender::BoneBlender(SkeletonModifier* host_, const PString& boneName_, Particle* bone_)
    : host(host_), boneName(boneName_), bone(bone_)
{
}

BoneBlender::BoneBlender(const BoneBlender& o) : host(o.host), boneName(o.boneName), bone(o.bone)
{
    modifiers.AppendChunks(o.modifiers);
}

BoneBlender::~BoneBlender() {}

BoneBlender& BoneBlender::operator=(const BoneBlender& o)
{
    host = o.host;
    boneName = o.boneName;
    bone = o.bone;
    modifiers.RemoveAll();
    modifiers.AppendChunks(o.modifiers);
    return *this;
}

bool __cdecl BoneBlender::Add(BoneModifier* modifier) { return InsertBefore(modifier); }

bool __cdecl BoneBlender::InsertBefore(BoneModifier* modifier)
{
    InsertSorted(modifiers, modifier);
    return true;
}

bool __cdecl BoneBlender::InsertBefore(BoneModifier* modifier, const BoneModifier* before)
{
    return InsertRelative(modifiers, modifier, before, false);
}

bool __cdecl BoneBlender::InsertAfter(BoneModifier* modifier)
{
    InsertAfterEqual(modifiers, modifier);
    return true;
}

bool __cdecl BoneBlender::InsertAfter(BoneModifier* modifier, const BoneModifier* after)
{
    return InsertRelative(modifiers, modifier, after, true);
}

bool __cdecl BoneBlender::Remove(const PString& name)
{
    for (FastDynamicArray<BoneModifier*>::Iterator it = modifiers.First(); it != modifiers.End(); ++it) {
        if ((*it)->GetName() == name) {
            modifiers.Remove(it);
            return true;
        }
    }
    return false;
}

bool __cdecl BoneBlender::Remove(const Modifier* modifier)
{
    for (FastDynamicArray<BoneModifier*>::Iterator it = modifiers.First(); it != modifiers.End(); ++it) {
        if (static_cast<const Modifier*>(*it) == modifier) {
            modifiers.Remove(it);
            return true;
        }
    }
    return false;
}

void __thiscall BoneBlender::RemoveAll() { modifiers.RemoveAll(); }

// 0x10011700: only FIXED | ALWAYS bypasses the shared influence budget.
bool __cdecl BoneBlender::UpdateBoneModifiers(float dt)
{
    Profile profile(&blendInfo);
    float remaining = 1.0f;
    bool active = true;
    for (auto it = modifiers.First(); it != modifiers.End(); ++it) {
        BoneModifier* m = *it;
        const bool last = m->GetUpdateFlag(BoneModifier::FINAL);
        const bool fixed = m->GetUpdateFlag(BoneModifier::FIXED);
        if (fixed && m->GetUpdateFlag(BoneModifier::ALWAYS)) {
            if (bone) {
                const bool enabled = bone->GetEnabled();
                const float weight = m->GetInfluence(boneName);
                m->UpdateBone(boneName, bone, dt, enabled, weight);
            }
        } else if (!fixed && !(remaining > 0.0f)) {
            if (m->GetRootBone() == boneName) {
                m->SetComplete(true);
                active = false;
            }
        } else {
            float weight = m->GetInfluence(boneName);
            // The fixed path clamps strictly above the remainder, the ordinary path at equality too.
            if (fixed ? weight > remaining : weight >= remaining) {
                weight = remaining;
                remaining = 0.0f;
            } else {
                remaining -= weight;
            }
            if (bone) m->UpdateBone(boneName, bone, dt, bone->GetEnabled(), weight);
        }
        if (last) break;
    }
    return active;
}

const PString& __cdecl BoneBlender::GetBoneName() const { return boneName; }

Particle* __cdecl BoneBlender::GetBone() { return bone; }

const Particle* __cdecl BoneBlender::GetBone() const { return bone; }

void __cdecl BoneBlender::SetBone(Particle* bone_) { bone = bone_; }

BoneModifier* __cdecl BoneBlender::GetFirstReplaceable(float priority)
{
    for (FastDynamicArray<BoneModifier*>::Iterator it = modifiers.First(); it != modifiers.End(); ++it) {
        BoneModifier* modifier = *it;
        if (modifier->GetPriority() == priority && !modifier->GetUpdateFlag(BoneModifier::FIXED)) return modifier;
    }
    return nullptr;
}

// ---- SkeletonModifier -----------------------------------------------------------------------------------------

SkeletonModifier::SkeletonModifier(Particle* particle, float priority)
    : ModifierList(), Modifier(PString("JETSkeletonModifier"), priority)
{
    CreateBlenders(particle);
}

SkeletonModifier::SkeletonModifier(Particle* particle, ModifierHost* host, float priority)
    : ModifierList(), Modifier(host, PString("JETSkeletonModifier"), priority)
{
    CreateBlenders(particle);
}

SkeletonModifier::SkeletonModifier(Particle* particle, RenderKernel* kernel, float priority)
    : ModifierList(), Modifier(kernel, PString("JETSkeletonModifier"), priority)
{
    CreateBlenders(particle);
}

SkeletonModifier::SkeletonModifier(const SkeletonModifier& o)
    : ModifierList(o), Modifier(static_cast<const Modifier&>(o))
{
    blenders.AppendChunks(o.blenders);
}

SkeletonModifier::~SkeletonModifier()
{
    if (ModifierHost* host = Modifier::GetHost()) host->Remove(static_cast<Modifier*>(this));
    {
        SingleLock lock(ModifierLock(), true);
        while (!blenders.IsEmpty()) {
            BoneBlender* blender = *blenders.First();
            blenders.Remove(blenders.First());
            delete blender;
        }
    }
}

SkeletonModifier& SkeletonModifier::operator=(const SkeletonModifier& o)
{
    ModifierList::operator=(o);
    Modifier::operator=(static_cast<const Modifier&>(o));
    blenders.RemoveAll();
    blenders.AppendChunks(o.blenders);
    return *this;
}

ModifierHost::Result __cdecl SkeletonModifier::Add(Modifier* modifier)
{
    return InsertAfter(modifier);  // 0x10010fe0: virtual slot 6, unlike ModifierList::Add
}

ModifierHost::Result __cdecl SkeletonModifier::InsertBefore(Modifier* modifier)
{
    SingleLock lock(ModifierLock(), true);
    if (AddToBoneBlenders(modifier, nullptr, true).code) return 2;
    ModifierList::InsertBefore(modifier);
    return 0;
}

ModifierHost::Result __cdecl SkeletonModifier::InsertBefore(Modifier* modifier, const Modifier* before)
{
    SingleLock lock(ModifierLock(), true);
    if (AddToBoneBlenders(modifier, before, true).code) return 2;
    ModifierList::InsertBefore(modifier, before);
    return 0;
}

ModifierHost::Result __cdecl SkeletonModifier::InsertAfter(Modifier* modifier)
{
    SingleLock lock(ModifierLock(), true);
    if (AddToBoneBlenders(modifier, nullptr, false).code) return 2;
    ModifierList::InsertAfter(modifier);
    return 0;
}

ModifierHost::Result __cdecl SkeletonModifier::InsertAfter(Modifier* modifier, const Modifier* after)
{
    SingleLock lock(ModifierLock(), true);
    if (AddToBoneBlenders(modifier, after, false).code) return 2;
    ModifierList::InsertAfter(modifier, after);
    return 0;
}

ModifierHost::Result __cdecl SkeletonModifier::Remove(const Modifier* modifier)
{
    SingleLock lock(ModifierLock(), true);
    bool removed = true;
    for (FastDynamicArray<BoneBlender*>::Iterator it = blenders.First(); it != blenders.End(); ++it)
        if (!(*it)->Remove(modifier)) removed = false;
    const ModifierHost::Result result = ModifierList::Remove(modifier);
    return removed ? result : ModifierHost::Result(5);
}

ModifierHost::Result __cdecl SkeletonModifier::Remove(const PString& name)
{
    SingleLock lock(ModifierLock(), true);
    bool removed = true;
    for (FastDynamicArray<BoneBlender*>::Iterator it = blenders.First(); it != blenders.End(); ++it)
        if (!(*it)->Remove(name)) removed = false;
    const ModifierHost::Result result = ModifierList::Remove(name);
    return removed ? result : ModifierHost::Result(5);
}

void __cdecl SkeletonModifier::RemoveAll()
{
    SingleLock lock(ModifierLock(), true);
    for (FastDynamicArray<BoneBlender*>::Iterator it = blenders.First(); it != blenders.End(); ++it)
        (*it)->RemoveAll();
    ModifierList::RemoveAll();
}

ModifierHost::Result __cdecl SkeletonModifier::UpdateModifiers(float dt)
{
    return ModifierList::UpdateModifiers(dt);
}

Modifier::Result __cdecl SkeletonModifier::Update(float dt)
{
    // Modifier::complete is private; the original reads the same bit (+0x28 here is Modifier +0x10).
    if (reinterpret_cast<unsigned char*>(static_cast<Modifier*>(this))[0x10] & 1) return 2;
    SingleLock lock(ModifierLock(), true);
    ModifierList::UpdateModifiers(dt);
    for (FastDynamicArray<BoneBlender*>::Iterator it = blenders.First(); it != blenders.End(); ++it)
        (*it)->UpdateBoneModifiers(dt);
    return 0;
}

PString __cdecl SkeletonModifier::GetRootBone() const
{
    SingleLock lock(ModifierLock(), true);
    if (!blenders.IsEmpty()) return (*blenders.First())->GetBoneName();
    return PString();
}

int __cdecl SkeletonModifier::GetNumBones() const
{
    SingleLock lock(ModifierLock(), true);
    return static_cast<int>(blenders.Count());
}

bool __cdecl SkeletonModifier::RemoveBlender(BoneBlender* blender, bool deleteBlender)
{
    SingleLock lock(ModifierLock(), true);
    for (FastDynamicArray<BoneBlender*>::Iterator it = blenders.First(); it != blenders.End(); ++it) {
        if (*it == blender) {
            blenders.Remove(it);
            if (deleteBlender) delete blender;
            return true;
        }
    }
    return false;
}

unsigned int __cdecl SkeletonModifier::RemoveBlenders(const FastDynamicArray<BoneBlender*>& list, bool deleteBlenders)
{
    SingleLock lock(ModifierLock(), true);
    unsigned int removed = 0;
    for (FastDynamicArray<BoneBlender*>::ConstIterator it = list.First(); it != list.End(); ++it)
        if (RemoveBlender(*it, deleteBlenders)) ++removed;
    return removed;
}

// 0x1006bb10: match each old blender at most once, even when several particles have the same name.
void __cdecl SkeletonModifier::SwitchParticles(Particle* particle, FastDynamicArray<BoneBlender*>* old,
                                               FastDynamicArray<BoneBlender*>* current)
{
    SingleLock lock(ModifierLock(), true);
    UnlinkBlenders();
    FastDynamicArray<BoneBlender*> unmatched;
    unmatched.AppendChunks(blenders);
    ForEachBone(particle, [&](Particle* child, const PString& name) {
        auto it = unmatched.First();
        while (it != unmatched.End() && (*it)->GetBoneName() != name) ++it;
        BoneBlender* blender;
        if (it != unmatched.End()) {
            blender = *it;
            blender->SetBone(child);
            unmatched.Remove(it);
        } else {
            blender = new BoneBlender(this, name, child);
            blenders.Add(blender);
            if (current) current->Add(blender);
        }
        blender->UpdateBoneModifiers(0.0f);
    });
    if (old) old->AppendChunks(unmatched);
}

// 0x1006c790: ordinary modifiers belong to the host list only.
ModifierHost::Result __cdecl SkeletonModifier::AddToBoneBlenders(Modifier* modifier, const Modifier* other, bool before)
{
    SingleLock lock(ModifierLock(), true);
    auto* m = dynamic_cast<BoneModifier*>(modifier);
    auto* anchor = dynamic_cast<const BoneModifier*>(other);
    if (!m || (other && !anchor)) return 0;
    if (blenders.IsEmpty()) return 2;
    if (other && modifier->GetPriority() != other->GetPriority()) return 4;

    DynamicArray<PString> names;
    m->EnumerateBones(names);
    BoneBlender* first = *blenders.First();
    const bool useFirst = names.First() == names.End();
    if (!m->GetUpdateFlag(BoneModifier::FIXED)) {
        BoneBlender* root = useFirst ? first : GetBoneBlender(m->GetRootBone());
        const auto* replace = (root ? root : first)->GetFirstReplaceable(m->GetPriority());
        // An empty enumeration always prefers the replacement. Named bones respect explicit anchors.
        if (replace && (useFirst || (!before && !anchor))) {
            anchor = replace;
            before = true;
        }
    }
    auto insert = [&](BoneBlender* blender) {
        if (before) {
            if (anchor) blender->InsertBefore(m, anchor);
            else blender->InsertBefore(m);
        } else {
            if (anchor) blender->InsertAfter(m, anchor);
            else blender->InsertAfter(m);
        }
    };
    if (useFirst) {
        insert(first);
        m->SetRootBone(first->GetBoneName());
        return 0;
    }
    bool found = false;
    for (auto it = names.First(); it != names.End(); ++it) {
        BoneBlender* blender = GetBoneBlender(*it);
        if (!blender) continue;
        insert(blender);
        if (!found) m->SetRootBone(*it);
        found = true;
    }
    return found ? 0 : 2;
}

void __cdecl SkeletonModifier::CreateBlenders(Particle* particle)
{
    if (!particle) return;
    SingleLock lock(ModifierLock(), true);
    ForEachBone(particle, [&](Particle* child, const PString& name) {
        blenders.Add(new BoneBlender(this, name, child));
    });
}

BoneBlender* __cdecl SkeletonModifier::GetBoneBlender(const PString& name)
{
    SingleLock lock(ModifierLock(), true);
    for (FastDynamicArray<BoneBlender*>::Iterator it = blenders.First(); it != blenders.End(); ++it)
        if ((*it)->GetBoneName() == name) return *it;
    return nullptr;
}

void __cdecl SkeletonModifier::UnlinkBlenders()
{
    SingleLock lock(ModifierLock(), true);
    for (FastDynamicArray<BoneBlender*>::Iterator it = blenders.First(); it != blenders.End(); ++it)
        (*it)->SetBone(nullptr);
}

}  // namespace Jet
