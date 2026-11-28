// GTASABodyMorph —— 通过外推衣服网格的 normal/fat/ripped 混合权重来放大体型。
//
// 原理：
//   CClothesBuilder::ConstructGeometryArray 会用
//       v = n*normal + f*fat + m*ripped   (n + f + m = 1)
//   把每件衣服的三套网格烘焙成一套。原版权重被 clamp 在 [0,1]；
//   这里在进入原函数前重映射权重，允许负权重 / 大于 1 的权重，
//   从而得到“比 normal 更瘦 / 比 fat 更胖”的外推结果。
//
//   按部位（torso / head / hands / legs / ...）分别使用不同系数。
//
//   接缝羽化：torso/legs 等部位在腰、脖子、脚踝处是独立网格的共享边界。
//   如果两个部位系数不同，边界会错开。羽化会在 BlendGeometry 前后把
//   “额外变形”按顶点高度淡出到 [General] 的基准形状，使边界两侧重新贴合。
//
// 目标版本：GTA San Andreas 1.0 US（模块基址 0x400000）。

#include <windows.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <new>
#include <utility>

#include "safetyhook.hpp"

#include "config.h"
#include "log.h"

namespace {

constexpr uintptr_t kImageBase = 0x400000;

constexpr uintptr_t kConstructGeometryArray = 0x5A55A0;
constexpr uintptr_t kConstructTextures      = 0x5A6040;
constexpr uintptr_t kBlendGeometry3         = 0x5A4940;
constexpr uintptr_t kRebuildPlayerIfNeeded  = 0x5A8390;
constexpr uintptr_t kRebuildPlayer          = 0x5A82C0;
constexpr uintptr_t kGameProcess            = 0x53BEE0;  // CGame::Process，每帧一次

constexpr uintptr_t kGetAtomicWithName  = 0x5A4810;  // GetAtomicWithName(clump, name)
constexpr uintptr_t kAtomicGeometryOffset = 0x18;    // RpAtomic::geometry（RwObject 含 parent，共 8 字节）

using FnConstruct   = void(__cdecl*)(void**, unsigned int*, float, float, float);
using FnBlend       = void*(__cdecl*)(void*, const char*, const char*, const char*, float, float, float);
using FnRebuild     = void(__cdecl*)(void*, bool);
using FnGetAtomic   = void*(__cdecl*)(void*, const char*);
using FnGameProcess = void(__cdecl*)();

safetyhook::InlineHook g_hookGeometry;
safetyhook::InlineHook g_hookBlend;
safetyhook::InlineHook g_hookTextures;
safetyhook::InlineHook g_hookRebuildCheck;
safetyhook::InlineHook g_hookGameProcess;

bool  g_blendHooked = false;
void* g_playerPed   = nullptr;

int  g_activeParts[PART_COUNT]{};
int  g_activeCount = 0;
int  g_cursor      = 0;

bool g_partLogged[PART_COUNT]{};
bool g_featherLogged[PART_COUNT]{};

// ---------------------------------------------------------------------------
// RenderWare 3.7 数据结构（只用到顶点部分；布局与 RW SDK 头文件一致）
// ---------------------------------------------------------------------------
namespace rw {

struct Vec3 {
    float x, y, z;
};

struct Sphere {
    Vec3  center;
    float radius;
};

struct MorphTarget {
    void*  parentGeom;
    Sphere boundingSphere;
    Vec3*  verts;
    Vec3*  normals;
};

struct Object {
    unsigned char type;
    unsigned char subType;
    unsigned char flags;
    unsigned char privateFlags;
    void*         parent; // RwObject 在 RW 3.7 里带 parent，所以是 8 字节
};

struct MaterialList {
    void** materials;
    int    numMaterials;
    int    space;
};

struct Geometry {
    Object         object;            // 0x00 (8)
    unsigned int   flags;             // 0x08
    unsigned short lockedSinceLastInst;// 0x0C
    short          refCount;          // 0x0E
    int            numTriangles;      // 0x10
    int            numVertices;       // 0x14
    int            numMorphTargets;   // 0x18
    int            numTexCoordSets;   // 0x1C
    MaterialList   matList;           // 0x20
    void*          triangles;         // 0x2C
    void*          preLitLum;         // 0x30
    void*          texCoords[8];      // 0x34
    void*          mesh;              // 0x54
    void*          repEntry;          // 0x58
    MorphTarget*   morphTarget;       // 0x5C
};

static_assert(offsetof(MorphTarget, verts) == 0x14, "RW 3.7 RpMorphTarget layout");
static_assert(offsetof(MorphTarget, normals) == 0x18, "RW 3.7 RpMorphTarget layout");
static_assert(offsetof(Geometry, numVertices) == 0x14, "RW 3.7 RpGeometry layout");
static_assert(offsetof(Geometry, morphTarget) == 0x5C, "RW 3.7 RpGeometry layout");

} // namespace rw

// 检查一段内存是否已提交、可读/可写，避免把错误的指针写坏。
bool RangeOk(const void* ptr, size_t bytes, bool writable) {
    if (!ptr || bytes == 0) {
        return false;
    }

    auto addr = reinterpret_cast<uintptr_t>(ptr);
    const auto end = addr + bytes;
    if (end < addr) {
        return false;
    }

    MEMORY_BASIC_INFORMATION mbi{};
    while (addr < end) {
        if (!VirtualQuery(reinterpret_cast<LPCVOID>(addr), &mbi, sizeof(mbi))) {
            return false;
        }
        if (mbi.State != MEM_COMMIT) {
            return false;
        }

        const DWORD prot = mbi.Protect & 0xFF;
        if (prot == PAGE_NOACCESS || prot == PAGE_GUARD) {
            return false;
        }
        if (writable) {
            if (!(mbi.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) {
                return false;
            }
        } else {
            if (!(mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                                 PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) {
                return false;
            }
        }

        const auto next = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        if (next <= addr) {
            return false;
        }
        addr = next;
    }
    return true;
}

// RpAtomic::geometry（调用前已用 RangeOk 校验过 atomic 指针）
rw::Geometry* ReadAtomicGeometry(void* atomic) {
    return *reinterpret_cast<rw::Geometry**>(reinterpret_cast<unsigned char*>(atomic) + kAtomicGeometryOffset);
}

// 把原版权重 (normal, fat, muscle) 映射成外推后的权重。
bool Remap(float& normal, float& fat, float& muscle, const PartConfig& pc) {    const float taper = 1.0f - std::clamp(fat, 0.0f, 1.0f);
    const float f = fat * pc.fatGain - pc.thin * taper;
    const float m = muscle * pc.muscleGain - pc.muscleBias;
    const float n = 1.0f - f - m;

    if (!std::isfinite(f) || !std::isfinite(m) || !std::isfinite(n)) {
        return false;
    }
    if (f < -3.0f || f > 4.0f || m < -3.0f || m > 4.0f) {
        return false;
    }

    normal = n;
    fat    = f;
    muscle = m;
    return true;
}

bool SameWeights(const PartConfig& a, const PartConfig& b) {
    const auto close = [](float x, float y) { return std::fabs(x - y) < 1e-6f; };
    return close(a.fatGain, b.fatGain) && close(a.thin, b.thin)
        && close(a.muscleGain, b.muscleGain) && close(a.muscleBias, b.muscleBias);
}

// ---------------------------------------------------------------------------
// 接缝羽化
// ---------------------------------------------------------------------------
enum class Edge {
    None,
    Top,
    Bottom,
    Both,
};

Edge EdgeForPart(int part) {
    switch (part) {
    case PART_TORSO: return Edge::Both;   // 腰 + 脖子/肩
    case PART_LEGS:  return Edge::Both;   // 腰 + 脚踝
    case PART_HEAD:  return Edge::Bottom; // 脖子
    case PART_SHOES: return Edge::Top;    // 脚踝
    default:         return Edge::None;   // 手、饰品不羽化
    }
}

struct FeatherData {
    rw::Vec3* baseVerts   = nullptr;
    rw::Vec3* baseNormals = nullptr;
    float*    fade        = nullptr;
    int       count       = 0;
};

void FreeFeather(FeatherData& d) {
    delete[] d.baseVerts;
    delete[] d.baseNormals;
    delete[] d.fade;
    d = {};
}

// 在调用原 BlendGeometry 之前，读取三套源网格，计算 [General] 基准形状和每个顶点的淡出系数。
bool BuildFeather(void* clump, int part, float n0, float f0, float m0, float band, FeatherData& out) {
    __try {
        if (!clump || band <= 0.001f || !RangeOk(clump, 4, false)) {
            return false;
        }

        const auto getAtomic = reinterpret_cast<FnGetAtomic>(kGetAtomicWithName);

        void* an = getAtomic(clump, "normal");
        void* af = getAtomic(clump, "fat");
        void* ar = getAtomic(clump, "ripped");
        if (!an || !af || !ar) {
            return false;
        }
        if (!RangeOk(an, kAtomicGeometryOffset + 4, false)
            || !RangeOk(af, kAtomicGeometryOffset + 4, false)
            || !RangeOk(ar, kAtomicGeometryOffset + 4, false)) {
            return false;
        }

        auto* gn = ReadAtomicGeometry(an);
        auto* gf = ReadAtomicGeometry(af);
        auto* gr = ReadAtomicGeometry(ar);
        if (!RangeOk(gn, sizeof(rw::Geometry), false)
            || !RangeOk(gf, sizeof(rw::Geometry), false)
            || !RangeOk(gr, sizeof(rw::Geometry), false)) {
            return false;
        }

        const int nv = gn->numVertices;
        if (nv <= 0 || nv > 65535 || gf->numVertices != nv || gr->numVertices != nv) {
            return false;
        }
        if (gn->numMorphTargets < 1 || !gn->morphTarget || !gf->morphTarget || !gr->morphTarget) {
            return false;
        }

        auto* mtN = gn->morphTarget;
        auto* mtF = gf->morphTarget;
        auto* mtR = gr->morphTarget;
        if (!RangeOk(mtN, sizeof(rw::MorphTarget), false)
            || !RangeOk(mtF, sizeof(rw::MorphTarget), false)
            || !RangeOk(mtR, sizeof(rw::MorphTarget), false)) {
            return false;
        }
        // 额外的一致性校验：morphTarget->parentGeom 必须指回自己的 geometry。
        if (mtN->parentGeom != gn || mtF->parentGeom != gf || mtR->parentGeom != gr) {
            return false;
        }

        auto* vn = mtN->verts;
        auto* vf = mtF->verts;
        auto* vr = mtR->verts;
        const size_t vbytes = static_cast<size_t>(nv) * sizeof(rw::Vec3);
        if (!RangeOk(vn, vbytes, false) || !RangeOk(vf, vbytes, false) || !RangeOk(vr, vbytes, false)) {
            return false;
        }

        auto* nn = mtN->normals;
        auto* nf = mtF->normals;
        auto* nr = mtR->normals;
        const bool haveNormals = nn && nf && nr
            && RangeOk(nn, vbytes, false) && RangeOk(nf, vbytes, false) && RangeOk(nr, vbytes, false);

        float zmin = FLT_MAX;
        float zmax = -FLT_MAX;
        for (int i = 0; i < nv; ++i) {
            const float z = vn[i].z;
            zmin = std::min(zmin, z);
            zmax = std::max(zmax, z);
        }
        if (zmax - zmin <= band) {
            return false;
        }

        const Edge edge = EdgeForPart(part);
        if (edge == Edge::None) {
            return false;
        }

        auto* baseVerts   = new (std::nothrow) rw::Vec3[nv];
        auto* baseNormals = haveNormals ? new (std::nothrow) rw::Vec3[nv] : nullptr;
        auto* fade        = new (std::nothrow) float[nv];
        if (!baseVerts || !fade || (haveNormals && !baseNormals)) {
            delete[] baseVerts;
            delete[] baseNormals;
            delete[] fade;
            return false;
        }

        for (int i = 0; i < nv; ++i) {
            baseVerts[i] = {
                n0 * vn[i].x + f0 * vf[i].x + m0 * vr[i].x,
                n0 * vn[i].y + f0 * vf[i].y + m0 * vr[i].y,
                n0 * vn[i].z + f0 * vf[i].z + m0 * vr[i].z,
            };
            if (haveNormals) {
                baseNormals[i] = {
                    n0 * nn[i].x + f0 * nf[i].x + m0 * nr[i].x,
                    n0 * nn[i].y + f0 * nf[i].y + m0 * nr[i].y,
                    n0 * nn[i].z + f0 * nf[i].z + m0 * nr[i].z,
                };
            }

            const float tBottom = std::clamp((vn[i].z - zmin) / band, 0.0f, 1.0f);
            const float tTop    = std::clamp((zmax - vn[i].z) / band, 0.0f, 1.0f);

            float t = 1.0f;
            switch (edge) {
            case Edge::Bottom: t = tBottom; break;
            case Edge::Top:    t = tTop; break;
            case Edge::Both:   t = std::min(tBottom, tTop); break;
            default:           t = 1.0f; break;
            }
            fade[i] = t;
        }

        out.baseVerts   = baseVerts;
        out.baseNormals = baseNormals;
        out.fade        = fade;
        out.count       = nv;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// 原 BlendGeometry 返回后，把额外变形按 fade 拉回基准形状。
void ApplyFeather(void* result, const FeatherData& d) {
    __try {
        if (!result || d.count <= 0 || !d.baseVerts || !d.fade) {
            return;
        }

        auto* g = static_cast<rw::Geometry*>(result);
        if (!RangeOk(g, sizeof(rw::Geometry), false) || !g->morphTarget) {
            return;
        }
        if (g->numVertices < d.count) {
            return;
        }

        auto* v = g->morphTarget->verts;
        const size_t vbytes = static_cast<size_t>(d.count) * sizeof(rw::Vec3);
        if (!RangeOk(v, vbytes, true)) {
            return;
        }

        for (int i = 0; i < d.count; ++i) {
            const float t = d.fade[i];
            v[i].x = d.baseVerts[i].x + t * (v[i].x - d.baseVerts[i].x);
            v[i].y = d.baseVerts[i].y + t * (v[i].y - d.baseVerts[i].y);
            v[i].z = d.baseVerts[i].z + t * (v[i].z - d.baseVerts[i].z);
        }

        auto* nr = g->morphTarget->normals;
        if (nr && d.baseNormals && RangeOk(nr, vbytes, true)) {
            for (int i = 0; i < d.count; ++i) {
                const float t = d.fade[i];
                nr[i].x = d.baseNormals[i].x + t * (nr[i].x - d.baseNormals[i].x);
                nr[i].y = d.baseNormals[i].y + t * (nr[i].y - d.baseNormals[i].y);
                nr[i].z = d.baseNormals[i].z + t * (nr[i].z - d.baseNormals[i].z);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // 读/写失败就保持原 Blend 结果。
    }
}

void __cdecl Hook_ConstructGeometryArray(void** out, unsigned int* keys, float normal, float fat, float muscle) {
    g_activeCount = 0;
    g_cursor      = 0;
    if (keys) {
        for (int i = 0; i < PART_COUNT; ++i) {
            if (keys[i]) {
                g_activeParts[g_activeCount++] = i;
            }
        }
    }

    if (!g_blendHooked && g_cfg.enabled) {
        float n = normal, f = fat, m = muscle;
        if (Remap(n, f, m, g_cfg.global)) {
            g_hookGeometry.call<void>(out, keys, n, f, m);
            return;
        }
    }
    g_hookGeometry.call<void>(out, keys, normal, fat, muscle);
}

void* __cdecl Hook_BlendGeometry(void* clump, const char* name0, const char* name1, const char* name2,
                                 float normal, float fat, float muscle) {
    int part = -1;
    if (g_cursor < g_activeCount) {
        part = g_activeParts[g_cursor++];
    }

    if (!g_cfg.enabled) {
        return g_hookBlend.call<void*>(clump, name0, name1, name2, normal, fat, muscle);
    }

    const PartConfig& pc = (part >= 0) ? g_cfg.parts[part] : g_cfg.global;

    float n = normal, f = fat, m = muscle;
    if (!Remap(n, f, m, pc)) {
        return g_hookBlend.call<void*>(clump, name0, name1, name2, normal, fat, muscle);
    }

    FeatherData feather{};
    bool feathered = false;

    if (g_cfg.seamFeather && part >= 0 && pc.seamFade > 0.001f
        && EdgeForPart(part) != Edge::None && !SameWeights(pc, g_cfg.global)) {
        float n0 = normal, f0 = fat, m0 = muscle;
        if (Remap(n0, f0, m0, g_cfg.global)) {
            feathered = BuildFeather(clump, part, n0, f0, m0, pc.seamFade, feather);
            if (!feathered && !g_featherLogged[part]) {
                Log("part %s: seam feather skipped (geometry unavailable)", kPartNames[part]);
                g_featherLogged[part] = true;
            }
        }
    }

    void* result = g_hookBlend.call<void*>(clump, name0, name1, name2, n, f, m);
    if (feathered) {
        ApplyFeather(result, feather);
        if (!g_featherLogged[part]) {
            Log("part %s: seam feather band=%.3f", kPartNames[part], pc.seamFade);
            g_featherLogged[part] = true;
        }
    }
    FreeFeather(feather);

    if (part >= 0 && !g_partLogged[part]) {
        Log("part %s: normal %.3f -> %.3f | fat %.3f -> %.3f | muscle %.3f -> %.3f",
            kPartNames[part], normal, n, fat, f, muscle, m);
        g_partLogged[part] = true;
    }

    return result;
}

void __cdecl Hook_ConstructTextures(void* dict, unsigned int* hashes, float normal, float fat, float muscle) {
    if (g_cfg.enabled && g_cfg.affectTextures) {
        float n = normal, f = fat, m = muscle;
        if (Remap(n, f, m, g_cfg.global)) {
            g_hookTextures.call<void>(dict, hashes, n, f, m);
            return;
        }
    }
    g_hookTextures.call<void>(dict, hashes, normal, fat, muscle);
}

void __cdecl Hook_RebuildPlayerIfNeeded(void* ped) {
    if (ped) {
        g_playerPed = ped;
    }
    g_hookRebuildCheck.call<void>(ped);
}

// CGame::Process 每帧调用一次，且已经跑完了 CWorld::Process，在这里重建最安全。
void __cdecl Hook_GameProcess() {
    g_hookGameProcess.call<void>();

    static bool wasDown = false;
    const bool isDown = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
    if (isDown && !wasDown && g_playerPed) {
        LoadConfig();
        Log("F10 pressed: forcing RebuildPlayer (ped=%p)", g_playerPed);
        reinterpret_cast<FnRebuild>(kRebuildPlayer)(g_playerPed, false);
    }
    wasDown = isDown;
}

DWORD WINAPI InitThread(LPVOID) {
    Sleep(1000);

    const auto exeBase = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
    if (exeBase != kImageBase) {
        Log("ERROR: image base is 0x%08X, expected 0x%08X. This mod only supports GTA SA 1.0 US.",
            static_cast<unsigned>(exeBase), static_cast<unsigned>(kImageBase));
        return 0;
    }

    LoadConfig();

    constexpr unsigned char kExpectedPrologue[8] = {0x83, 0xEC, 0x0C, 0x8B, 0x44, 0x24, 0x10, 0x53};

    const auto* p = reinterpret_cast<const unsigned char*>(kConstructGeometryArray);
    Log("target bytes @0x%08X: %02X %02X %02X %02X %02X %02X %02X %02X",
        static_cast<unsigned>(kConstructGeometryArray),
        p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);

    for (int i = 0; i < 8; ++i) {
        if (p[i] != kExpectedPrologue[i]) {
            Log("ERROR: prologue mismatch at byte %d (expected %02X, got %02X). Unsupported exe or already hooked.",
                i, kExpectedPrologue[i], p[i]);
            return 0;
        }
    }

    g_hookGeometry = safetyhook::create_inline(
        reinterpret_cast<void*>(kConstructGeometryArray),
        reinterpret_cast<void*>(&Hook_ConstructGeometryArray));
    Log("geometry hook: %s", g_hookGeometry ? "OK" : "FAILED");

    const auto* bp = reinterpret_cast<const unsigned char*>(kBlendGeometry3);
    Log("blend bytes @0x%08X: %02X %02X %02X %02X %02X %02X",
        static_cast<unsigned>(kBlendGeometry3), bp[0], bp[1], bp[2], bp[3], bp[4], bp[5]);

    if (bp[0] != 0xCC && bp[0] != 0x00) {
        auto result = safetyhook::InlineHook::create(
            reinterpret_cast<void*>(kBlendGeometry3),
            reinterpret_cast<void*>(&Hook_BlendGeometry));
        if (result) {
            g_hookBlend = std::move(*result);
        } else {
            Log("blend hook error: type=%d ip=%p",
                static_cast<int>(result.error().type), result.error().ip);
        }
    }
    g_blendHooked = static_cast<bool>(g_hookBlend);
    Log("blend hook: %s (per-part %s)", g_blendHooked ? "OK" : "FAILED",
        g_blendHooked ? "enabled" : "disabled, falling back to global weights");

    g_hookTextures = safetyhook::create_inline(
        reinterpret_cast<void*>(kConstructTextures),
        reinterpret_cast<void*>(&Hook_ConstructTextures));
    Log("texture hook: %s", g_hookTextures ? "OK" : "FAILED");

    g_hookRebuildCheck = safetyhook::create_inline(
        reinterpret_cast<void*>(kRebuildPlayerIfNeeded),
        reinterpret_cast<void*>(&Hook_RebuildPlayerIfNeeded));
    Log("rebuild-check hook: %s", g_hookRebuildCheck ? "OK" : "FAILED");

    // 每帧轮询 F10；放在 CGame::Process 之后，避开 CWorld::Process 的实体遍历。
    const auto* gp = reinterpret_cast<const unsigned char*>(kGameProcess);
    Log("game-process bytes @0x%08X: %02X %02X %02X %02X",
        static_cast<unsigned>(kGameProcess), gp[0], gp[1], gp[2], gp[3]);

    if (gp[0] != 0xCC && gp[0] != 0x00) {
        g_hookGameProcess = safetyhook::create_inline(
            reinterpret_cast<void*>(kGameProcess),
            reinterpret_cast<void*>(&Hook_GameProcess));
    }
    Log("game-process hook: %s", g_hookGameProcess ? "OK" : "FAILED");

    return 0;
}

} // namespace

BOOL WINAPI DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        CreateThread(nullptr, 0, &InitThread, nullptr, 0, nullptr);
    }
    return TRUE;
}
