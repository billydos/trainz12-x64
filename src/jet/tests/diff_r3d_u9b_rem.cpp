// Differential test of the U9b wave-4 remainder: ReferencePoint, the Cell statistics/tree operations and the
// PhysicalPortal camera/backface state, against Render3DCore_7c_orig.dll in one process.
//
// Every scenario runs on the same seeded buffers on both sides; the returned record (bytes plus counters) must be
// identical. Heap pointers are compared only for equality relationships, never as raw values.
//
// usage: diff_r3d_u9b_rem.exe <dir with Render3DCore_7c.dll, Render3DCore_7c_orig.dll and the Jet modules> [rounds]
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

struct Vec2 {
    float x, y;
};
struct Vec3 {
    float x, y, z;
};
struct Vec4 {
    float x, y, z, w;
};
struct Mat4 {
    float m[16];
};
struct PS {
    void* node;
};
struct It {
    void* node;
};

static_assert(sizeof(Vec2) == 8 && sizeof(Vec3) == 0xc && sizeof(Vec4) == 0x10, "vectors");
static_assert(sizeof(Mat4) == 0x40 && sizeof(PS) == 4 && sizeof(It) == 4, "objects");

static HMODULE mod[2];
static void* pstringCache;
static void* (*CreateNode)(void*, const unsigned char*);
static unsigned long long checks, bad;
static std::mt19937 rng(0x9b4e57);

static int Pick(int lo, int hi)
{
    return lo + static_cast<int>(rng() % static_cast<unsigned>(hi - lo + 1));
}

static float FRange(float lo, float hi)
{
    return std::uniform_real_distribution<float>(lo, hi)(rng);
}

static float Bits(uint32_t u)
{
    float f;
    std::memcpy(&f, &u, sizeof f);
    return f;
}

static float Awkward()
{
    switch (Pick(0, 9)) {
    case 0: return 0.0f;
    case 1: return -0.0f;
    case 2: return Bits(0x7f800000u);
    case 3: return Bits(0xff800000u);
    case 4: return Bits(0x7fc00000u);
    case 5: return Bits(0xffc00001u);
    case 6: return Bits(0x7fa00000u);
    default: return FRange(-10.0f, 10.0f);
    }
}

static float Val(bool awkward)
{
    return awkward ? Awkward() : FRange(-10.0f, 10.0f);
}

static Vec3 RandomVec(bool awkward)
{
    return Vec3{Val(awkward), Val(awkward), Val(awkward)};
}

static Vec4 RandomQuat(bool awkward)
{
    return Vec4{Val(awkward), Val(awkward), Val(awkward), Val(awkward)};
}

template <class F>
static F Proc(int side, const char* name)
{
    auto p = reinterpret_cast<F>(GetProcAddress(mod[side], name));
    if (!p) {
        std::printf("missing export %s in %s\n", name, side ? "orig" : "ours");
        std::exit(2);
    }
    return p;
}

static void Check(bool ok, const char* what)
{
    ++checks;
    if (!ok) {
        ++bad;
        std::printf("MISMATCH %s\n", what);
    }
}

static void CheckBytes(const void* a, const void* b, size_t n, const char* what)
{
    const bool ok = std::memcmp(a, b, n) == 0;
    if (!ok) {
        for (size_t i = 0; i < n; ++i) {
            if (static_cast<const unsigned char*>(a)[i] != static_cast<const unsigned char*>(b)[i]) {
                std::printf("%s first diff +0x%x ours=%02x orig=%02x\n", what, static_cast<unsigned>(i),
                            static_cast<const unsigned char*>(a)[i], static_cast<const unsigned char*>(b)[i]);
                break;
            }
        }
    }
    Check(ok, what);
}

static void* Node(int index)
{
    static void* made[8];
    static bool init = false;
    if (!init) {
        const char* texts[8] = {"", "alpha", "beta", "gamma", "delta", "host", "leaf", "path/leaf"};
        for (int i = 0; i < 8; ++i)
            made[i] = CreateNode(pstringCache, reinterpret_cast<const unsigned char*>(texts[i]));
        init = true;
    }
    return made[index];
}

static PS Name(int index)
{
    PS p;
    p.node = Node(index);
    return p;
}

static void Seed(void* p, size_t n)
{
    auto* b = static_cast<unsigned char*>(p);
    for (size_t i = 0; i < n; ++i) b[i] = static_cast<unsigned char>(0xa0 + i * 7);
}

// ---- scenarios -----------------------------------------------------------------------------------------------

struct Record {
    std::vector<unsigned char> bytes;
    std::vector<unsigned int> words;

    void Byte(const void* p, size_t n) { bytes.insert(bytes.end(), static_cast<const unsigned char*>(p), static_cast<const unsigned char*>(p) + n); }
    void Word(unsigned int v) { words.push_back(v); }
    void Bool(bool v) { words.push_back(v ? 1u : 0u); }
};

struct Api {
    void(__thiscall* refCtor0)(void*);
    void(__thiscall* refCtorCopy)(void*, const void*);
    void(__thiscall* refCtorFull)(void*, const PS&, const Vec3&, const Vec4&);
    void(__thiscall* refDtor)(void*);
    void*(__thiscall* refAssign)(void*, const void*);
    PS*(__cdecl* refGetName)(const void*);
    void(__cdecl* refSetName)(void*, const PS&);
    Vec3*(__cdecl* refGetPosition)(const void*);
    void(__cdecl* refSetPosition)(void*, const Vec3&);
    Vec4*(__cdecl* refGetOrientation)(const void*);
    void(__cdecl* refSetOrientation)(void*, const Vec4&);
    void(__cdecl* refSubNames)(const PS&, PS&, PS&);

    unsigned(__cdecl* cellGetStat)(int);
    const unsigned*(__cdecl* cellGetStats)();
    void(__cdecl* cellReset)();
    void(__cdecl* cellResetAll)();
    void(__thiscall* cellCtor0)(void*);
    void(__thiscall* cellCtorCopy)(void*, const void*);
    void(__thiscall* cellDtor)(void*);
    void(__cdecl* cellAdd)(void*, void*);
    bool(__cdecl* cellRemove)(void*, void*);
    void*(__cdecl* cellMoved)(void*, void*, void*);
    void(__cdecl* cellCull)(void*, void*, const Mat4*);
    void(__cdecl* cellAll)(void*, void*, void*, const Mat4*, int);
    void(__thiscall* viewCtor)(void*, void*, void*, const void*);
    void(__thiscall* viewDtor)(void*);
    void(__cdecl* viewAdd)(void*, void*, const Mat4*);
    Vec4*(__cdecl* frustum)(void*);
    void(__thiscall* cameraDtor)(void*);

    void(__thiscall* pCtor0)(void*);
    void(__thiscall* pCtorCopy)(void*, const void*);
    void(__thiscall* pDtor)(void*);
    void(__cdecl* pSetPosition)(void*, const Vec3&);
    void(__cdecl* pSetCell)(void*, void*);
    void*(__cdecl* pGetCell)(void*);

    void(__thiscall* cameraCtor0)(void*);
    void(__thiscall* cameraCtorPos)(void*, const Vec3&, const Vec4&);
    void(__cdecl* cameraSetPosition)(void*, const Vec3&);

    void(__thiscall* ppCtor)(void*, void*, const Vec2&);
    void(__thiscall* ppDtor)(void*);
    void(__cdecl* ppCull)(void*, void*, const Mat4*);
    bool(__cdecl* ppBack)(const void*, const void*);
    void*(__cdecl* ppCreateCamera)(const void*, void*, const Vec3*, void*, Mat4*);
};

static Api a[2];

static void LoadApi(int s)
{
    Api& q = a[s];
    q.refCtor0 = Proc<void(__thiscall*)(void*)>(s, "??0ReferencePoint@Jet@@QAE@XZ");
    q.refCtorCopy = Proc<void(__thiscall*)(void*, const void*)>(s, "??0ReferencePoint@Jet@@QAE@ABV01@@Z");
    q.refCtorFull = Proc<void(__thiscall*)(void*, const PS&, const Vec3&, const Vec4&)>(
        s, "??0ReferencePoint@Jet@@QAE@ABVPString@1@ABVVector3@1@ABVQuaternion@1@@Z");
    q.refDtor = Proc<void(__thiscall*)(void*)>(s, "??1ReferencePoint@Jet@@QAE@XZ");
    q.refAssign = Proc<void*(__thiscall*)(void*, const void*)>(s, "??4ReferencePoint@Jet@@QAEAAV01@ABV01@@Z");
    q.refGetName = Proc<PS*(__cdecl*)(const void*)>(s, "?GetName@ReferencePoint@Jet@@QBAABVPString@2@XZ");
    q.refSetName = Proc<void(__cdecl*)(void*, const PS&)>(s, "?SetName@ReferencePoint@Jet@@QAAXABVPString@2@@Z");
    q.refGetPosition = Proc<Vec3*(__cdecl*)(const void*)>(s, "?GetPosition@ReferencePoint@Jet@@QBAABVVector3@2@XZ");
    q.refSetPosition =
        Proc<void(__cdecl*)(void*, const Vec3&)>(s, "?SetPosition@ReferencePoint@Jet@@QAAXABVVector3@2@@Z");
    q.refGetOrientation =
        Proc<Vec4*(__cdecl*)(const void*)>(s, "?GetOrientation@ReferencePoint@Jet@@QBAABVQuaternion@2@XZ");
    q.refSetOrientation =
        Proc<void(__cdecl*)(void*, const Vec4&)>(s, "?SetOrientation@ReferencePoint@Jet@@QAAXABVQuaternion@2@@Z");
    q.refSubNames = Proc<void(__cdecl*)(const PS&, PS&, PS&)>(
        s, "?GetSubNames@ReferencePoint@Jet@@SAXABVPString@2@AAV32@1@Z");

    q.cellGetStat = Proc<unsigned(__cdecl*)(int)>(s, "?GetStat@Cell@Jet@@SAIW4Stats@12@@Z");
    q.cellGetStats = Proc<const unsigned*(__cdecl*)()>(s, "?GetStats@Cell@Jet@@SAPBIXZ");
    q.cellReset = Proc<void(__cdecl*)()>(s, "?Reset@Cell@Jet@@SAXXZ");
    q.cellResetAll = Proc<void(__cdecl*)()>(s, "?ResetAll@Cell@Jet@@SAXXZ");
    q.cellCtor0 = Proc<void(__thiscall*)(void*)>(s, "??0Cell@Jet@@QAE@XZ");
    q.cellCtorCopy = Proc<void(__thiscall*)(void*, const void*)>(s, "??0Cell@Jet@@QAE@ABV01@@Z");
    q.cellDtor = Proc<void(__thiscall*)(void*)>(s, "??1Cell@Jet@@UAE@XZ");
    q.cellAdd = Proc<void(__cdecl*)(void*, void*)>(s, "?Add@Cell@Jet@@UAAXPAVParticle@2@@Z");
    q.cellRemove = Proc<bool(__cdecl*)(void*, void*)>(s, "?Remove@Cell@Jet@@UAA_NPAVParticle@2@@Z");
    q.cellMoved = Proc<decltype(q.cellMoved)>(s, "?ObjectMoved@Cell@Jet@@EAAPAVCellNode@2@PAVParticle@2@PAV32@@Z");
    q.cellCull = Proc<decltype(q.cellCull)>(s, "?Cull@Cell@Jet@@UAAXAAVViewPoint@2@ABVMatrix4@2@@Z");
    q.cellAll = Proc<decltype(q.cellAll)>(s, "?AddAllToVisible@Cell@Jet@@AAAXPAVCellNode@2@AAVViewPoint@2@ABVMatrix4@2@H@Z");
    q.viewCtor = Proc<decltype(q.viewCtor)>(
        s, "??0ViewPoint@Jet@@QAE@PAV?$Array@UVisibleElement@Jet@@$0IA@@1@PAVRenderKernel@1@PBVViewPort@1@@Z");
    q.viewDtor = Proc<decltype(q.viewDtor)>(s, "??1ViewPoint@Jet@@QAE@XZ");
    q.viewAdd = Proc<decltype(q.viewAdd)>(s, "?Add@ViewPoint@Jet@@QAAXPAVElement@2@ABVMatrix4@2@@Z");
    q.frustum = Proc<decltype(q.frustum)>(s, "?GetFrustum@Camera@Jet@@QAAPAVPlane@2@XZ");
    q.cameraDtor = Proc<decltype(q.cameraDtor)>(s, "??1Camera@Jet@@UAE@XZ");

    q.pCtor0 = Proc<void(__thiscall*)(void*)>(s, "??0Particle@Jet@@QAE@XZ");
    q.pCtorCopy = Proc<void(__thiscall*)(void*, const void*)>(s, "??0Particle@Jet@@QAE@ABV01@@Z");
    q.pDtor = Proc<void(__thiscall*)(void*)>(s, "??1Particle@Jet@@UAE@XZ");
    q.pSetPosition = Proc<void(__cdecl*)(void*, const Vec3&)>(s, "?SetPosition@Particle@Jet@@UAAXABVVector3@2@@Z");
    q.pSetCell = Proc<decltype(q.pSetCell)>(s, "?SetCell@Particle@Jet@@QAAXPAVCell@2@@Z");
    q.pGetCell = Proc<decltype(q.pGetCell)>(s, "?GetCell@Particle@Jet@@QAAPAVCell@2@XZ");

    q.cameraCtor0 = Proc<void(__thiscall*)(void*)>(s, "??0Camera@Jet@@QAE@XZ");
    q.cameraCtorPos = Proc<void(__thiscall*)(void*, const Vec3&, const Vec4&)>(
        s, "??0Camera@Jet@@QAE@ABVVector3@1@ABVQuaternion@1@@Z");
    q.cameraSetPosition =
        Proc<void(__cdecl*)(void*, const Vec3&)>(s, "?SetPosition@Camera@Jet@@UAAXABVVector3@2@@Z");

    q.ppCtor = Proc<void(__thiscall*)(void*, void*, const Vec2&)>(s, "??0PhysicalPortal@Jet@@QAE@PAVCell@1@ABVVector2@1@@Z");
    q.ppDtor = Proc<void(__thiscall*)(void*)>(s, "??1PhysicalPortal@Jet@@UAE@XZ");
    q.ppCull = Proc<void(__cdecl*)(void*, void*, const Mat4*)>(
        s, "?Cull@PhysicalPortal@Jet@@UAAXAAVViewPoint@2@ABVMatrix4@2@@Z");
    q.ppBack = Proc<bool(__cdecl*)(const void*, const void*)>(
        s, "?IsBackfacing@PhysicalPortal@Jet@@IBA_NPBVCamera@2@@Z");
    q.ppCreateCamera = Proc<void*(__cdecl*)(const void*, void*, const Vec3*, void*, Mat4*)>(
        s, "?CreateCamera@PhysicalPortal@Jet@@MBAPAVCamera@2@PAV32@PBVVector3@2@PAXAAVMatrix4@2@@Z");
}

static void RunReferencePoint(int s, Record& r)
{
    alignas(16) unsigned char o0[0x20];
    alignas(16) unsigned char o1[0x20];
    alignas(16) unsigned char o2[0x20];
    Seed(o0, sizeof o0);
    Seed(o1, sizeof o1);
    Seed(o2, sizeof o2);

    a[s].refCtor0(o0);
    r.Byte(o0, 0x20);  // only the name is cleared; the rest keeps the seed
    a[s].refCtor0(o0);

    const Vec3 p1 = RandomVec(checks % 7 == 0);
    const Vec4 q1 = RandomQuat(checks % 7 == 0);
    a[s].refCtorFull(o1, Name(1), p1, q1);
    r.Byte(o1, 0x20);

    a[s].refCtorCopy(o2, o1);
    r.Byte(o2, 0x20);

    const Vec3 p2 = RandomVec(checks % 7 == 0);
    const Vec4 q2 = RandomQuat(checks % 7 == 0);
    a[s].refAssign(o2, o0);
    r.Byte(o2, 0x20);
    a[s].refSetName(o2, Name(3));
    a[s].refSetPosition(o2, p2);
    a[s].refSetOrientation(o2, q2);
    r.Byte(o2, 0x20);
    r.Byte(a[s].refGetName(o2), 4);
    r.Byte(a[s].refGetPosition(o2), 0xc);
    r.Byte(a[s].refGetOrientation(o2), 0x10);

    PS first{};
    PS second{};
    a[s].refSubNames(Name(7), first, second);
    r.Byte(&first.node, 4);
    r.Byte(&second.node, 4);
    const char* ft = first.node ? reinterpret_cast<const char*>(first.node) + 0x18 : "";
    const char* st = second.node ? reinterpret_cast<const char*>(second.node) + 0x18 : "";
    r.Byte(ft, std::strlen(ft) + 1);
    r.Byte(st, std::strlen(st) + 1);

    a[s].refDtor(o2);
    a[s].refDtor(o1);
}

static void RunCellStats(int s, Record& r)
{
    a[s].cellResetAll();
    for (int i = 0; i < 19; ++i) r.Word(a[s].cellGetStat(i));

    alignas(16) unsigned char cell0[0x158];
    alignas(16) unsigned char cell1[0x158];
    Seed(cell0, sizeof cell0);
    Seed(cell1, sizeof cell1);
    a[s].cellCtor0(cell0);
    a[s].cellCtor0(cell1);
    {
        // the cell's private bounding volume copies its extents from the cell node at +0x30..0x44 (vtable slot 17)
        char* const cell = reinterpret_cast<char*>(cell0);
        char* const bv = *reinterpret_cast<char**>(cell + 0x4c);
        char* const node = *reinterpret_cast<char**>(cell + 0x12c);
        unsigned* const dirty = reinterpret_cast<unsigned*>(bv + 4);
        *dirty |= 8u;
        const float extents[6] = {1.5f, -2.25f, 3.0f, 4.0f, -5.5f, 6.25f};
        std::memcpy(node + 0x30, extents, sizeof extents);
        void** const vt = *reinterpret_cast<void***>(bv);
        reinterpret_cast<void(__cdecl*)(void*)>(vt[17])(bv);
        r.Word(*dirty);
        for (int i = 0; i < 6; ++i) {
            float f;
            std::memcpy(&f, bv + 0x28 + 4 * i, 4);
            unsigned u;
            std::memcpy(&u, &f, 4);
            r.Word(u);
        }
    }
    for (int i = 0; i < 19; ++i) r.Word(a[s].cellGetStat(i));

    a[s].cellReset();
    for (int i = 0; i < 19; ++i) r.Word(a[s].cellGetStat(i));

    a[s].cellDtor(cell1);
    a[s].cellDtor(cell0);
}

static void RunCellTree(int s, Record& r)
{
    alignas(16) unsigned char cell[0x158];
    alignas(16) unsigned char p0[0x12c];
    alignas(16) unsigned char p1[0x12c];
    a[s].cellCtor0(cell);
    a[s].pCtor0(p0);
    a[s].pCtor0(p1);

    const Vec3 v0 = RandomVec(checks % 7 == 0);
    const Vec3 v1 = RandomVec(checks % 7 == 0);
    a[s].pSetPosition(p0, v0);
    a[s].pSetPosition(p1, v1);
    a[s].cellAdd(cell, p0);
    a[s].cellAdd(cell, p1);
    void* const n0 = *reinterpret_cast<void**>(p0 + 0x24);
    void* const n1 = *reinterpret_cast<void**>(p1 + 0x24);
    r.Bool(n0 != nullptr && n0 == n1);
    r.Word(*reinterpret_cast<unsigned*>(static_cast<unsigned char*>(n0) + 0x24));
    r.Byte(static_cast<unsigned char*>(n0) + 0x30, 0x18);
    r.Word(*reinterpret_cast<unsigned*>(cell + 0x130));
    r.Word(a[s].cellGetStat(0));

    // a second add of the same particle is a no-op
    a[s].cellAdd(cell, p0);
    r.Word(*reinterpret_cast<unsigned*>(static_cast<unsigned char*>(n0) + 0x24));
    r.Word(*reinterpret_cast<unsigned*>(cell + 0x130));
    r.Bool(a[s].cellRemove(cell, p1));
    r.Bool(*reinterpret_cast<void**>(p1 + 0x24) == nullptr);
    r.Word(*reinterpret_cast<unsigned*>(cell + 0x130));
    r.Word(a[s].cellGetStat(0));

    // re-add, then remove the other one: the original's root rebuild is only exercised with a non-empty node
    a[s].cellAdd(cell, p1);
    r.Bool(a[s].cellRemove(cell, p0));
    r.Bool(*reinterpret_cast<void**>(p0 + 0x24) == nullptr);
    r.Word(*reinterpret_cast<unsigned*>(cell + 0x130));
    r.Word(a[s].cellGetStat(0));

    a[s].cellDtor(cell);
    a[s].pDtor(p1);
    a[s].pDtor(p0);
}

static void RunCellTransfers(int s, Record& r)
{
    alignas(16) unsigned char cells[2][0x158]{}, anchors[2][0x12c]{}, particle[0x12c]{};
    a[s].cellResetAll();
    a[s].pCtor0(particle);
    for (int i = 0; i < 2; ++i) {
        a[s].cellCtor0(cells[i]);
        a[s].pCtor0(anchors[i]);
        a[s].pSetPosition(anchors[i], {2.f + i, -3.f, 1.f});
        a[s].cellAdd(cells[i], anchors[i]);
    }
    a[s].pSetPosition(particle, {5, -4, 3});
    for (int to : {-1, 0, 0, 1, -1, -1, 0, -1}) {
        void* target = to < 0 ? nullptr : cells[to];
        a[s].pSetCell(particle, target);
        Check(a[s].pGetCell(particle) == target, "SetCell owner");
        r.Word(a[s].cellGetStat(0));
        for (auto& cell : cells) {
            auto* root = *reinterpret_cast<unsigned char**>(cell + 0x12c);
            r.Word(*reinterpret_cast<unsigned*>(cell + 0x130));
            r.Word(*reinterpret_cast<unsigned*>(root + 0x24));
            r.Byte(root + 0x30, sizeof(Vec3) * 2);
        }
    }
    for (int i = 0; i < 2; ++i) {
        if (s == 0) {
            // Retail dereferences the first item of the empty root; check the local safety fix separately.
            a[s].pSetCell(anchors[i], nullptr);
            auto* root = *reinterpret_cast<unsigned char**>(cells[i] + 0x12c);
            const Vec3 empty[2]{};
            Check(!a[s].pGetCell(anchors[i]) && !*reinterpret_cast<unsigned*>(cells[i] + 0x130) &&
                  !*reinterpret_cast<unsigned*>(root + 0x24) && !std::memcmp(root + 0x30, empty, sizeof empty),
                  "last detach clears the cell");
        }
        a[s].cellDtor(cells[i]);
        a[s].pDtor(anchors[i]);
    }
    a[s].pDtor(particle);
    a[s].cellResetAll();
}

struct ParticleChunk {
    ParticleChunk *next, *prev;
    unsigned count;
    void* items[13];
};
struct CellNode {
    CellNode *parent, *child[2];
    void* cell;
    float split;
    int axis;
    ParticleChunk* head;
    unsigned unknown1c, depth, count, state;
    float unknown;
    Vec3 min, max;
    unsigned char flags;
};
static_assert(sizeof(CellNode) == 0x4c && sizeof(ParticleChunk) == 0x40);

// Link a split tree to a real cell without requiring a display and a culling pass. Each borrowed
// chunk keeps an anchor so neither DLL will free it. Repeated entries model a straddling particle.
static void RunSplitTree(int s, Record& r, float center, bool omitLeft, bool move)
{
    alignas(16) unsigned char cell[0x158]{}, anchor[0x12c]{}, particle[0x12c]{};
    a[s].cellCtor0(cell);
    a[s].pCtor0(anchor);
    a[s].pCtor0(particle);
    a[s].cellAdd(cell, anchor);
    a[s].cellAdd(cell, particle);
    auto* root = *reinterpret_cast<CellNode**>(cell + 0x12c);
    CellNode nodes[6]{};
    ParticleChunk chunks[6]{};
    for (int i = 0; i < 6; ++i) {
        CellNode& n = nodes[i];
        n.parent = i < 2 ? root : &nodes[(i - 2) / 2];
        n.parent->child[i % 2] = &n;
        n.cell = cell;
        n.axis = i < 2 ? 1 : -1;
        n.count = i == 4 && omitLeft ? 1 : 2;
        n.head = &chunks[i];
        chunks[i] = {n.head, n.head, n.count, {anchor, particle}};
    }
    root->axis = 0;
    CellNode* leaf = &nodes[3];
    leaf->min = {2, center - 3, 5};
    leaf->max = {4, center + 3, 7};
    auto& owner = *reinterpret_cast<CellNode**>(particle + 0x24);
    owner = leaf;
    if (move) {
        owner = static_cast<CellNode*>(a[s].cellMoved(cell, particle, leaf));
        Check(owner == root, "ObjectMoved returns root");
    } else {
        Check(a[s].cellRemove(cell, particle) && !owner, "Remove detaches split particle");
    }
    r.Word(root->count);
    r.Word(root->head->count);
    r.Word(*reinterpret_cast<unsigned*>(cell + 0x130));
    for (const CellNode& n : nodes) {
        r.Word(n.count);
        r.Word(n.head->count);
        r.Bool(n.head->items[0] == anchor);
    }
    root->child[0] = root->child[1] = nullptr;
    a[s].cellDtor(cell);
    a[s].pDtor(particle);
    a[s].pDtor(anchor);
}

static void RunLeafBounds(int s, Record& r)
{
    alignas(16) unsigned char cell[0x158]{}, particles[15][0x12c]{};
    a[s].cellCtor0(cell);
    auto* root = *reinterpret_cast<CellNode**>(cell + 0x12c);
    for (auto& p : particles) {
        a[s].pCtor0(p);
        a[s].cellAdd(cell, p);
    }
    // Populate both chunks, leaving one stale box to force virtual recalculation.
    for (int i = 0; i < 15; ++i) {
        auto* volume = *reinterpret_cast<unsigned char**>(particles[i] + 0x4c);
        volume[4] &= ~8u;
        auto* box = reinterpret_cast<Vec3*>(volume + 0x28);
        box[0] = {-2, -1, -1};
        box[1] = {1, 2, 1};
        if (i == 1) box[0].x = -9;
        if (i == 6) {
            volume[4] |= 8;
            box[1].y = 100;
        }
        if (i == 14) {
            box[0] = {-3, -4, -2};
            box[1] = {3, 4, 50};
        }
    }
    root->min = {-7, -10, -15};
    root->max = {8, 20, 19};
    root->flags = 0x40;
    for (int i : {0, 14, 13, 1}) {
        Check(a[s].cellRemove(cell, particles[i]), "multi-chunk removal");
        r.Byte(&root->min, sizeof(Vec3) * 2);
        r.Word(root->flags);
        r.Word(root->count);
        r.Word(root->head->count);
        r.Word(root->head->next->count);
        r.Bool(root->head->items[0] == particles[i == 1 ? 2 : 1]);
    }
    a[s].cellDtor(cell);
    for (auto& p : particles) a[s].pDtor(p);
}

struct CullParticle {
    alignas(16) unsigned char object[0x12c];
    unsigned id;
    const Api* api;
    Record* trace;
};

// Keep the real visit markers and transforms. Only replace the visibility decision and the draw sink.
static bool __cdecl TestParticle(CullParticle* p, const void*)
{
    p->trace->Word(0x10000 + p->id);
    return p->id % 5 != 2;
}

static void __cdecl SubmitParticle(CullParticle* p, void* view, const Mat4* matrix)
{
    p->trace->Word(0x20000 + p->id);
    p->trace->Word(p->api->cellGetStat(14));
    p->trace->Word(p->api->cellGetStat(15));
    p->api->viewAdd(view, p, matrix);
}

static void RecordNode(Record& r, const CellNode* n, const CellNode* parent, const void* cell)
{
    r.Bool(n->parent == parent && n->cell == cell);
    r.Word(n->axis);
    r.Word(n->depth);
    r.Word(n->count);
    r.Word(n->state);
    r.Word(n->flags & 1);
    r.Byte(&n->min, 2 * sizeof(Vec3));
    if (auto* chunk = n->head) {
        do {
            r.Word(chunk->count);
            for (unsigned i = 0; i < chunk->count; ++i) {
                auto* p = static_cast<CullParticle*>(chunk->items[i]);
                r.Word(p->id);
                r.Bool(*reinterpret_cast<CellNode**>(p->object + 0x24) == n);
            }
            chunk = chunk->next;
        } while (chunk != n->head);
    }
    if (n->axis >= 0) {
        r.Byte(&n->split, sizeof(float));
        for (auto* child : n->child) RecordNode(r, child, n, cell);
    }
}

struct CullCase {
    const char* name;
    unsigned count;
    Vec4 plane;
    Vec3 extent = {4, 3, 3};
    unsigned depth = 0, splits = 0;
    bool portal = false;
};

static void RunCull(int s, Record& r, const CullCase& test, bool& portalState)
{
    const Api& api = a[s];
    HMODULE rs = GetModuleHandleA("RenderSystem_7c.dll");
    auto reset = reinterpret_cast<void(__cdecl*)()>(GetProcAddress(rs, "?ResetVisited@Element@Jet@@SAXXZ"));
    auto visit = reinterpret_cast<void(__cdecl*)(void*)>(GetProcAddress(rs, "?SetVisited@Element@Jet@@UBAXXZ"));
    auto visited = reinterpret_cast<bool(__cdecl*)(const void*)>(GetProcAddress(rs, "?IsVisited@Element@Jet@@QBA_NXZ"));
    if (!reset || !visit || !visited) std::exit(2);
    struct Visible { Mat4 matrix; void* element; unsigned key; } items[512]{};
    struct { unsigned count, capacity; Visible* data; } list{0, 512, items};
    alignas(16) unsigned char cell[0x158]{}, camera[0x264]{}, view[0x70]{};
    api.cellResetAll();
    api.cellCtor0(cell);
    api.cameraCtorPos(camera, {1, 0, 0.5f}, {0, 0, 0, 1});
    *reinterpret_cast<float*>(camera + 0x140) = 1;
    Vec4* planes = api.frustum(camera);
    for (int i = 0; i < 6; ++i) planes[i] = {0, 0, 1, -64};
    planes[0] = test.plane;
    planes[5] = {0, -1, 0, -8};
    api.viewCtor(view, &list, nullptr, nullptr);
    *reinterpret_cast<void**>(view + 4) = camera;
    const Mat4 matrix{{0, 2, 0, 0, -3, 0, 0, 0, 0, 0, 4, 0, 5, 6, 7, 1}};
    auto& root = *reinterpret_cast<CellNode**>(cell + 0x12c);
    CellNode* const saved = root;
    const bool wide = test.count == 256;
    std::vector<CellNode> tree(wide ? 511 : 0);
    std::vector<ParticleChunk> chunks(wide ? 256 : 0);
    if (wide) {
        // A 256-leaf frontier wraps the 128-entry queue before it grows. Only leaves borrow chunks.
        root = tree.data();
        for (unsigned i = 0; i < tree.size(); ++i) {
            CellNode& n = tree[i];
            n.parent = i ? &tree[(i - 1) / 2] : nullptr;
            n.cell = cell;
            n.min = {-4, -4, -4};
            n.max = {4, 4, 4};
            n.flags = 1;
            n.axis = -1;
            if (i < 255) {
                n.axis = i % 3;
                n.child[0] = &tree[2 * i + 1];
                n.child[1] = &tree[2 * i + 2];
            }
        }
    }
    std::vector<CullParticle> particles(test.count + 1);
    void* slots[48];
    void** original = nullptr;
    auto add = [&](unsigned i) {
        CullParticle& p = particles[i];
        api.pCtor0(&p);
        p.id = i;
        p.api = &api;
        p.trace = &r;
        const float x = i == 19 ? 4.f : static_cast<float>(i % 5) - 2;
        api.pSetPosition(&p, {x, x, x});
        if (wide) {
            CellNode& leaf = tree[255 + i];
            leaf.count = 1;
            leaf.head = &chunks[i];
            chunks[i] = {leaf.head, leaf.head, 1, {&p}};
            *reinterpret_cast<CellNode**>(p.object + 0x24) = &leaf;
        } else {
            api.cellAdd(cell, &p);
            auto* volume = *reinterpret_cast<unsigned char**>(p.object + 0x4c);
            volume[4] &= ~8u;
            auto* box = reinterpret_cast<Vec3*>(volume + 0x28);
            box[0] = {x - 1, x - 1, x - 1};
            box[1] = {x + 1, x + 1, x + 1};
        }
        auto& table = *reinterpret_cast<void***>(p.object);
        if (!original) {
            original = table;
            std::memcpy(slots, table, sizeof slots);
            slots[3] = reinterpret_cast<void*>(&SubmitParticle);
            slots[30] = reinterpret_cast<void*>(&TestParticle);
        }
        table = slots;
    };
    unsigned count = test.count;
    for (unsigned i = 0; i < count; ++i) add(i);
    const Vec3 e = test.extent;
    root->min = {-e.x, -e.y, -e.z};
    root->max = e;
    root->depth = test.depth;
    const_cast<unsigned*>(api.cellGetStats())[9] = test.splits;
    auto pass = [&](bool all, bool portal) {
        reset();
        if (count > 1) visit(&particles[1]);
        portalState = portal;
        list.count = 0;
        *reinterpret_cast<unsigned*>(view + 0x64) = 0;
        if (all) api.cellAll(cell, root, view, &matrix, 17);
        else api.cellCull(cell, view, &matrix);
        r.Word(list.count);
        r.Word(*reinterpret_cast<unsigned*>(view + 0x64));
        for (unsigned i = 0; i < list.count; ++i) {
            const Visible& item = list.data[i];
            r.Word(item.element == cell ? ~0u : static_cast<CullParticle*>(item.element)->id);
            r.Word(item.key);
            r.Byte(&item.matrix, sizeof(Mat4));
        }
        for (unsigned i = 0; i < count; ++i) {
            r.Bool(visited(&particles[i]));
            r.Bool(*reinterpret_cast<CellNode**>(particles[i].object + 0x24) == root);
        }
        r.Byte(api.cellGetStats(), 19 * sizeof(unsigned));
        r.Byte(cell + 0x138, 8);
        r.Byte(cell + 0x144, 8);
        RecordNode(r, root, nullptr, cell);
    };
    pass(false, test.portal);
    if (root->axis >= 0) {
        if (!wide) add(count++);  // a new root entry must survive unchecked traversal, then redistribute
        pass(true, true);
        pass(false, false);
        pass(true, false);
    }
    root = saved;
    api.viewDtor(view);
    api.cameraDtor(camera);
    api.cellDtor(cell);
    for (unsigned i = 0; i < count; ++i) {
        auto& p = particles[i];
        *reinterpret_cast<void***>(p.object) = original;
        *reinterpret_cast<CellNode**>(p.object + 0x24) = nullptr;
        api.pDtor(&p);
    }
    api.cellResetAll();
}

static void CheckCull()
{
    auto* portal = reinterpret_cast<bool*>(GetProcAddress(GetModuleHandleA("DebugInterface_7c.dll"),
                                                         "?portalState@DebugAccess@Jet@@1_NA"));
    if (!portal) std::exit(2);
    const bool saved = *portal;
    const CullCase cases[] = {
        {"empty leaf", 0, {1, 0, 0, 0}},
        {"outside", 4, {1, 0, 0, 5}},
        {"inside checked", 5, {-1, 0, 0, -4}},
        {"inside unchecked", 5, {-1, 0, 0, -4}, {4, 3, 3}, 0, 0, true},
        {"touching far corner", 20, {-1, 1, -1, 10}},
        {"split X", 21, {-1, 1, -1, 0}},
        {"split Y, depth 17", 21, {1, 0, 0, 0}, {3, 5, 3}, 17},
        {"split tie Z, 29 prior splits", 21, {0, 0, -1, 0}, {4, 4, 4}, 0, 29},
        {"depth limit", 21, {0, 0, 1, 0}, {4, 3, 3}, 18},
        {"split limit", 21, {0, 1, 0, 0}, {4, 3, 3}, 0, 30},
        {"wrapped queues", 256, {1, 0, 0, 0}},
    };
    for (const auto& test : cases) {
        Record records[2];
        for (int s = 0; s < 2; ++s) RunCull(s, records[s], test, *portal);
        const auto& left = records[0];
        const auto& right = records[1];
        Check(left.words == right.words, test.name);
        if (left.bytes.size() == right.bytes.size())
            CheckBytes(left.bytes.data(), right.bytes.data(), left.bytes.size(), test.name);
        else
            Check(false, test.name);
    }
    *portal = saved;
}

// Check each relocated pointer against its own module, then compare every non-pointer byte.
static void RecordCamera(int s, Record& r, unsigned char* camera)
{
    auto ptr = [camera](unsigned offset) { return *reinterpret_cast<void**>(camera + offset); };
    Check(ptr(0) == Proc<void*>(s, "??_7Camera@Jet@@6B@") &&
          ptr(0x4c) == camera + 0x50 && ptr(0x50) == Proc<void*>(s, "??_7ParticleAxisAlignedBoundingBox@Jet@@6B@") &&
          ptr(0x58) == Proc<void*>(s, "??_7Sphere@Jet@@6B@") && ptr(0xe8) == camera, "warped camera pointers");
    r.Byte(camera + 4, 0x4c - 4);
    r.Byte(camera + 0x54, 4);
    r.Byte(camera + 0x5c, 0xe8 - 0x5c);
    r.Byte(camera + 0xec, 0x264 - 0xec);
}

static Record* drawTrace;

template<unsigned Slot, class... Args>
static bool __cdecl DisplayState(void*, Args... args)
{
    drawTrace->Word(Slot);
    (drawTrace->Word(args), ...);
    return true;
}

static void __cdecl ModelView(void*, const Mat4* matrix)
{
    drawTrace->Word(0x54);
    drawTrace->Byte(matrix, sizeof(*matrix));
}

static void __cdecl DrawQuad(void*, int format, int primitive, int kind, const void* vertices, unsigned count)
{
    drawTrace->Word(0xe0);
    drawTrace->Word(format);
    drawTrace->Word(primitive);
    drawTrace->Word(kind);
    drawTrace->Word(count);
    if (format == 3 && count == 4) drawTrace->Byte(vertices, 4 * 16);
}

static void RunPortalPasses(int s, Record& r)
{
    const Api& api = a[s];
    using Pass = void(__cdecl*)(void*, void*, void*, Mat4*, unsigned, unsigned);
    auto enter = Proc<Pass>(s, "?Enter@PhysicalPortal@Jet@@UAAXPAVDisplay@2@AAVViewPort@2@AAVMatrix4@2@II@Z");
    auto leave = Proc<Pass>(s, "?Leave@PhysicalPortal@Jet@@UAAXPAVDisplay@2@AAVViewPort@2@AAVMatrix4@2@II@Z");
    auto traverse = Proc<void(__cdecl*)(void*, void*, const Mat4*, void*)>(
        s, "?Traverse@PhysicalPortal@Jet@@UAAXAAVViewPoint@2@ABVMatrix4@2@PAVCamera@2@@Z");
    auto traversed = Proc<unsigned(__cdecl*)()>(s, "?GetTraversed@Portal@Jet@@SAIXZ");
    auto setGlobal = Proc<void(__cdecl*)(bool)>(s, "?SetEnableGlobalStencil@Portal@Jet@@SAX_N@Z");
    auto setStencil = Proc<void(__cdecl*)(void*, bool)>(s, "?SetStencil@Portal@Jet@@IAAX_N@Z");
    const bool saved = Proc<bool(__cdecl*)()>(s, "?GetEnableGlobalStencil@Portal@Jet@@SA_NXZ")();
    alignas(16) unsigned char camera[0x264]{}, dest[0x158]{}, portal[0x18c]{}, port[0xf4]{}, view[0x70]{};
    alignas(16) unsigned char kernel[0x90]{}, display[0x280]{}, state[0x200]{};
    void* slots[160]{};
    slots[0x50 / 4] = reinterpret_cast<void*>(&DisplayState<0x50>);
    slots[0x54 / 4] = reinterpret_cast<void*>(&ModelView);
    slots[0xac / 4] = reinterpret_cast<void*>(&DisplayState<0xac, bool>);
    slots[0xe0 / 4] = reinterpret_cast<void*>(&DrawQuad);
    slots[0x18c / 4] = reinterpret_cast<void*>(&DisplayState<0x18c, bool>);
    slots[0x1ac / 4] = reinterpret_cast<void*>(&DisplayState<0x1ac, int, unsigned>);
    slots[0x1b0 / 4] = reinterpret_cast<void*>(&DisplayState<0x1b0, int>);
    slots[0x1bc / 4] = reinterpret_cast<void*>(&DisplayState<0x1bc, bool, bool>);
    slots[0x1cc / 4] = reinterpret_cast<void*>(&DisplayState<0x1cc, int, int, int, unsigned, int, int, int>);
    slots[0x1d8 / 4] = reinterpret_cast<void*>(&DisplayState<0x1d8, int>);
    slots[0x1f0 / 4] = reinterpret_cast<void*>(&DisplayState<0x1f0, bool>);
    drawTrace = &r;
    *reinterpret_cast<void***>(display) = slots;
    *reinterpret_cast<void**>(display + 0x54) = state;
    *reinterpret_cast<unsigned*>(display + 0x3c) = 123;
    state[0x28] = 1;
    state[0x9c] = 15;
    state[0xa0] = 3;
    state[0xa1] = 4;
    *reinterpret_cast<void**>(port + 0x18) = kernel;
    *reinterpret_cast<void**>(port + 0x20) = camera;
    *reinterpret_cast<unsigned*>(port + 0x2c) = 640;
    *reinterpret_cast<void**>(kernel + 0x7c) = display;
    // Empty RenderingCacheManager ring at kernel+0x6c.
    *reinterpret_cast<void**>(kernel + 0x6c) = *reinterpret_cast<void**>(kernel + 0x70) = kernel + 0x6c;
    api.cellCtor0(dest);
    api.cameraCtorPos(camera, {1, -6, 3}, {0, 0, 0, 1});
    const Vec2 size{2.25f, 1.5f};
    api.ppCtor(portal, dest, size);
    Mat4 matrix{{0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 3, 5, 7, 1}};
    for (unsigned i = 0; i < 5; ++i) {
        setGlobal(i != 0);
        setStencil(portal, i != 1);
        *reinterpret_cast<int*>(camera + 0x1b4) = i % 3;
        *reinterpret_cast<float*>(camera + 0x12c) = 0.375f;
        *reinterpret_cast<float*>(camera + 0x140) = 0.3f;
        *reinterpret_cast<float*>(camera + 0x144) = 137.75f;
        const unsigned depth = i == 2 ? 1 : 6;
        const auto before = r.bytes.size();
        enter(portal, display, port, &matrix, depth, i & 1);
        Check(r.bytes.size() == before + (i >= 2 ? 192 : 0), "portal stencil draw count");
        r.Word(display[0x7c]);
        r.Byte(portal + 0x12c, 4);
        r.Byte(state, sizeof state);
        leave(portal, display, port, &matrix, depth, i & 1);
        r.Word(display[0x7c]);
        r.Byte(portal + 0x12c, 4);
        r.Byte(state, sizeof state);
    }
    drawTrace = nullptr;
    setGlobal(saved);
    struct Visible { Mat4 matrix; void* element; unsigned key; } items[4]{};
    struct { unsigned count, capacity; Visible* data; } list{0, 4, items};
    api.viewCtor(view, &list, kernel, port);
    api.pSetPosition(portal, {0, 1, -5});
    Vec4* planes = api.frustum(camera);
    for (int i = 0; i < 6; ++i) planes[i] = {0, 1, 0, -10};
    for (bool reject : {true, false}) {
        planes[0].w = reject ? 3.f : -3.f;
        const unsigned before = traversed();
        traverse(portal, view, &matrix, camera);
        Check(traversed() == before + 1, "portal counter includes clipped quads");
        Check(list.count == (reject ? 0u : 1u) && (reject || list.data[0].element == dest),
              "portal destination traversal");
        if (list.count) r.Byte(&list.data[0].matrix, sizeof(Mat4));
        r.Byte(view + 0x60, 16);
    }
    api.viewDtor(view);
    api.ppDtor(portal);

    // Non-commuting portal/reference transforms, both placement and matrix-only paths.
    const Vec3 points[] = {{-2, 1, -4}, {-2, 1, -2}, {2, 1, -2}, {2, 1, -4}};
    using PortalCtor = decltype(api.ppCtor);
    using PortalDtor = decltype(api.ppDtor);
    using Create = decltype(api.ppCreateCamera);
    Proc<PortalCtor>(s, "??0VirtualPortal@Jet@@QAE@PAVCell@1@ABVVector2@1@@Z")(portal, dest, size);
    Proc<void(__cdecl*)(void*, void*)>(s, "?SetReference@VirtualPortal@Jet@@QAAXPAVParticle@2@@Z")(portal, dest);
    api.pSetPosition(dest, {7, 4, -1});
    api.pSetPosition(portal, {1, 2, 3});
    *reinterpret_cast<Vec4*>(portal + 0x38) = {0, 0, 1, 0};
    auto create = Proc<Create>(s, "?CreateCamera@VirtualPortal@Jet@@MBAPAVCamera@2@PAV32@PBVVector3@2@PAXAAVMatrix4@2@@Z");
    alignas(16) unsigned char out[0x264];
    for (bool reflect : {false, true}) {
        camera[0x1b0] = reflect;
        Seed(out, sizeof out);
        Mat4 warp{};
        Check(create(portal, camera, points, nullptr, &warp) == nullptr, "virtual portal matrix only");
        r.Byte(&warp, sizeof warp);
        Check(create(portal, camera, points, out, &warp) == out, "virtual portal camera");
        r.Byte(&warp, sizeof warp);
        RecordCamera(s, r, out);
        api.cameraDtor(out);
    }
    Proc<PortalDtor>(s, "??1VirtualPortal@Jet@@UAE@XZ")(portal);
    Proc<PortalCtor>(s, "??0Mirror@Jet@@QAE@PAVCell@1@ABVVector2@1@@Z")(portal, dest, size);
    create = Proc<Create>(s, "?CreateCamera@Mirror@Jet@@MBAPAVCamera@2@PAV32@PBVVector3@2@PAXAAVMatrix4@2@@Z");
    for (bool reflect : {false, true}) {
        camera[0x1b0] = reflect;
        Seed(out, sizeof out);
        Check(create(portal, camera, points, out, &matrix) == out, "mirror camera");
        Check(out[0x1b0] == !reflect, "mirror flips reflection culling");
        r.Byte(&matrix, sizeof matrix);
        RecordCamera(s, r, out);
        api.cameraDtor(out);
    }
    Proc<PortalDtor>(s, "??1Mirror@Jet@@UAE@XZ")(portal);
    api.cameraDtor(camera);
    api.cellDtor(dest);
}

static void RunPortalCamera(int s, Record& r, bool special)
{
    alignas(16) unsigned char cell[0x158];
    alignas(16) unsigned char camera[0x264];
    alignas(16) unsigned char dest[0x158];
    alignas(16) unsigned char portal[0x148];
    Seed(cell, sizeof cell);
    Seed(camera, sizeof camera);
    Seed(dest, sizeof dest);
    Seed(portal, sizeof portal);
    a[s].cellCtor0(cell);
    a[s].cellCtor0(dest);
    a[s].cameraCtor0(camera);

    const Vec3 srcPos = RandomVec(special);
    const Vec3 dstPos = RandomVec(special);
    a[s].pSetPosition(cell, srcPos);
    a[s].pSetPosition(dest, dstPos);

    Vec2 size{1.0f, 2.0f};
    a[s].ppCtor(portal, dest, size);
    // put the portal in the source cell so CreateCamera takes the source-position path too
    a[s].cellAdd(cell, portal);

    const bool back = a[s].ppBack(portal, camera);
    r.Bool(back);

    Vec3 points[4];
    for (Vec3& p : points) p = RandomVec(special);
    Mat4 warp;
    std::memset(&warp, 0xee, sizeof warp);
    alignas(16) unsigned char out[0x264];
    Seed(out, sizeof out);
    void* const made = a[s].ppCreateCamera(portal, camera, points, out, &warp);
    r.Bool(made == out);
    r.Byte(&warp, sizeof warp);
    RecordCamera(s, r, out);
    a[s].cameraDtor(out);

    // null destination memory returns null and still writes the warp matrix
    Mat4 warp2;
    std::memset(&warp2, 0xee, sizeof warp2);
    r.Bool(a[s].ppCreateCamera(portal, camera, points, nullptr, &warp2) == nullptr);
    r.Byte(&warp2, sizeof warp2);

    a[s].ppDtor(portal);
    a[s].cameraDtor(camera);
    a[s].cellDtor(dest);
    a[s].cellDtor(cell);
}

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::printf("usage: diff_r3d_u9b_rem <bin dir> [rounds|--standalone]\n");
        return 2;
    }
    const std::string dir = argv[1];
    const bool standalone = argc > 2 && std::strcmp(argv[2], "--standalone") == 0;
    const int rounds = argc > 2 ? std::atoi(argv[2]) : 200;

    SetCurrentDirectoryA(dir.c_str());
    LoadLibraryA("KernelStandard_7c.dll");
    LoadLibraryA("Kernel_7c.dll");
    LoadLibraryA("KernelResource_7c.dll");
    LoadLibraryA("KernelResources_7c.dll");
    LoadLibraryA("Render2DCore_7c.dll");
    LoadLibraryA("RenderSystem_7c.dll");
    if (!standalone) mod[1] = LoadLibraryA((dir + "\\Render3DCore_7c_orig.dll").c_str());
    mod[0] = LoadLibraryA((dir + "\\Render3DCore_7c.dll").c_str());
    HMODULE ks = GetModuleHandleA("KernelStandard_7c.dll");
    if (!mod[0] || (!standalone && !mod[1]) || !ks) {
        std::printf("cannot load the modules from %s (%lu)\n", argv[1], GetLastError());
        return 2;
    }
    CreateNode = reinterpret_cast<void* (*)(void*, const unsigned char*)>(
        GetProcAddress(ks, "?Create@PStringCache@Jet@@QAAPAUNode@12@PBE@Z"));
    pstringCache = *reinterpret_cast<void**>(GetProcAddress(ks, "?cache@PString@Jet@@0PAVPStringCache@2@A"));
    if (!CreateNode || !pstringCache) {
        std::printf("no PString cache\n");
        return 2;
    }
    Record passes[2];
    for (int s = 0; s < (standalone ? 1 : 2); ++s) {
        LoadApi(s);
        RunPortalPasses(s, passes[s]);
    }
    if (standalone) {
        Check(!GetModuleHandleA("Render3DCore_7c_orig.dll"), "standalone portal traversal loaded original");
        std::printf("standalone: %u checks, %u mismatches\n", unsigned(checks), unsigned(bad));
        return bad ? 1 : 0;
    }
    Check(passes[0].words == passes[1].words, "portal display and stencil calls");
    Check(passes[0].bytes.size() == passes[1].bytes.size(), "portal state size");
    if (passes[0].bytes.size() == passes[1].bytes.size())
        CheckBytes(passes[0].bytes.data(), passes[1].bytes.data(), passes[0].bytes.size(), "portal pass state");
    Record transfers[2];
    for (int s = 0; s < 2; ++s) RunCellTransfers(s, transfers[s]);
    Check(transfers[0].words == transfers[1].words, "SetCell node, cell and live counts");
    Check(transfers[0].bytes == transfers[1].bytes, "SetCell bounds");

    Record tree[2];
    for (int s = 0; s < 2; ++s) {
        a[s].cellResetAll();
        RunSplitTree(s, tree[s], -1, false, false);
        RunSplitTree(s, tree[s], -1, true, false);
        RunSplitTree(s, tree[s], 0, false, false);
        RunSplitTree(s, tree[s], 1, false, false);
        RunSplitTree(s, tree[s], 1, true, true);
        RunLeafBounds(s, tree[s]);
        a[s].cellResetAll();
    }
    Check(tree[0].words == tree[1].words, "CellNode split traversal, chunk order, flags and counts");
    Check(tree[0].bytes == tree[1].bytes, "CellNode rebuilt and clipped bounds");
    CheckCull();

    for (int round = 0; round < rounds; ++round) {
        Record rec[2];
        rng.seed(0x1000u + round);
        RunReferencePoint(0, rec[0]);
        rng.seed(0x1000u + round);
        RunReferencePoint(1, rec[1]);
        if (rec[0].bytes != rec[1].bytes) {
            size_t n = rec[0].bytes.size() < rec[1].bytes.size() ? rec[0].bytes.size() : rec[1].bytes.size();
            for (size_t i = 0; i < n; ++i) if (rec[0].bytes[i] != rec[1].bytes[i]) {
                std::printf("ReferencePoint first diff +0x%x ours=%02x orig=%02x\n", (unsigned)i, rec[0].bytes[i], rec[1].bytes[i]); break;
            }
        }
        Check(rec[0].bytes == rec[1].bytes, "ReferencePoint bytes");
        Check(rec[0].words == rec[1].words, "ReferencePoint words");

        rec[0] = Record();
        rec[1] = Record();
        rng.seed(0x2000u + round);
        RunCellStats(0, rec[0]);
        rng.seed(0x2000u + round);
        RunCellStats(1, rec[1]);
        Check(rec[0].words == rec[1].words, "Cell stats");

        rec[0] = Record();
        rec[1] = Record();
        rng.seed(0x3000u + round);
        RunCellTree(0, rec[0]);
        rng.seed(0x3000u + round);
        RunCellTree(1, rec[1]);
        if (rec[0].bytes != rec[1].bytes) {
            size_t n = rec[0].bytes.size() < rec[1].bytes.size() ? rec[0].bytes.size() : rec[1].bytes.size();
            for (size_t i = 0; i < n; ++i) if (rec[0].bytes[i] != rec[1].bytes[i]) {
                std::printf("Cell tree first diff +0x%x ours=%02x orig=%02x\n", (unsigned)i, rec[0].bytes[i], rec[1].bytes[i]); break;
            }
        }
        Check(rec[0].bytes == rec[1].bytes, "Cell tree bytes");
        Check(rec[0].words == rec[1].words, "Cell tree words");

        rec[0] = Record();
        rec[1] = Record();
        rng.seed(0x4000u + round);
        RunPortalCamera(0, rec[0], round % 7 == 0);
        rng.seed(0x4000u + round);
        RunPortalCamera(1, rec[1], round % 7 == 0);
        if (rec[0].bytes != rec[1].bytes) {
            size_t n = rec[0].bytes.size() < rec[1].bytes.size() ? rec[0].bytes.size() : rec[1].bytes.size();
            for (size_t i = 0; i < n; ++i) if (rec[0].bytes[i] != rec[1].bytes[i]) {
                std::printf("Portal camera first diff +0x%x ours=%02x orig=%02x\n", (unsigned)i, rec[0].bytes[i], rec[1].bytes[i]); break;
            }
        }
        Check(rec[0].bytes == rec[1].bytes, "PhysicalPortal camera bytes");
        Check(rec[0].words == rec[1].words, "PhysicalPortal camera words");

        ++checks;  // one round
    }

    std::printf("%llu checks, %llu mismatches over %d rounds\n", checks, bad, rounds);
    return bad ? 1 : 0;
}
