// 集成测试：在 0x400000 基址的宿主进程里伪造
//   0x5A55A0 ConstructGeometryArray
//   0x5A4940 BlendGeometry(3)
//   0x5A6040 ConstructTextures
// 三个函数桩，加载 ASI 后模拟一次重建，验证按部位重映射是否正确。
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

static float g_n = -999.0f;
static float g_f = -999.0f;
static float g_m = -999.0f;

// 4MB 的 .bss：把镜像虚拟地址范围撑到覆盖 0x5A9000，避免和进程堆抢地址。
static unsigned char g_big[0x400000];

// 生成“把三个 float 参数写进 g_n/g_f/g_m 并返回 0”的函数桩。
// argOffset 是第一个 float 相对 esp 的偏移（cdecl 参数区）。
static void BuildStub(unsigned char* code, int argOffset) {
    const DWORD an = static_cast<DWORD>(reinterpret_cast<uintptr_t>(&g_n));
    const DWORD af = static_cast<DWORD>(reinterpret_cast<uintptr_t>(&g_f));
    const DWORD am = static_cast<DWORD>(reinterpret_cast<uintptr_t>(&g_m));

    std::memset(code, 0x90, 48);

    code[0]  = 0x8B; code[1]  = 0x54; code[2]  = 0x24; code[3]  = static_cast<unsigned char>(argOffset);
    code[4]  = 0x89; code[5]  = 0x15; std::memcpy(code + 6, &an, 4);
    code[10] = 0x8B; code[11] = 0x54; code[12] = 0x24; code[13] = static_cast<unsigned char>(argOffset + 4);
    code[14] = 0x89; code[15] = 0x15; std::memcpy(code + 16, &af, 4);
    code[20] = 0x8B; code[21] = 0x54; code[22] = 0x24; code[23] = static_cast<unsigned char>(argOffset + 8);
    code[24] = 0x89; code[25] = 0x15; std::memcpy(code + 26, &am, 4);

    code[30] = 0x33; code[31] = 0xC0;  // xor eax,eax
    code[32] = 0xC3;                   // ret
}

int main() {
    const auto self = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
    std::printf("image base = 0x%08X\n", static_cast<unsigned>(self));
    if (self != 0x400000) {
        std::printf("ERROR: host must be based at 0x400000\n");
        return 2;
    }

    const auto bssLo = reinterpret_cast<uintptr_t>(g_big);
    const auto bssHi = bssLo + sizeof(g_big);
    if (0x5A5000 < bssLo || 0x5A9000 > bssHi) {
        std::printf("ERROR: image does not cover the fake code range\n");
        return 3;
    }

    DWORD oldProtect = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(0x5A4000), 0x5000, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        std::printf("ERROR: VirtualProtect failed (%lu)\n", GetLastError());
        return 3;
    }

    // ConstructGeometryArray 桩：开头 8 字节与真实函数一致，后面记录参数。
    unsigned char cga[64] = {
        0x83, 0xEC, 0x0C,
        0x8B, 0x44, 0x24, 0x10,
        0x53,
        0x8B, 0x54, 0x24, 0x1C,
        0x89, 0x15, 0, 0, 0, 0,
        0x8B, 0x54, 0x24, 0x20,
        0x89, 0x15, 0, 0, 0, 0,
        0x8B, 0x54, 0x24, 0x24,
        0x89, 0x15, 0, 0, 0, 0,
        0x5B,
        0x83, 0xC4, 0x0C,
        0xC3
    };
    const DWORD an = static_cast<DWORD>(reinterpret_cast<uintptr_t>(&g_n));
    const DWORD af = static_cast<DWORD>(reinterpret_cast<uintptr_t>(&g_f));
    const DWORD am = static_cast<DWORD>(reinterpret_cast<uintptr_t>(&g_m));
    std::memcpy(cga + 14, &an, 4);
    std::memcpy(cga + 24, &af, 4);
    std::memcpy(cga + 34, &am, 4);
    std::memcpy(reinterpret_cast<void*>(0x5A55A0), cga, sizeof(cga));

    // BlendGeometry 桩：参数 (clump, s0, s1, s2, n, f, m) -> n 在 [esp+14h]。
    unsigned char blend[48];
    BuildStub(blend, 0x14);
    std::memcpy(reinterpret_cast<void*>(0x5A4940), blend, sizeof(blend));

    // ConstructTextures 桩：参数 (dict, hashes, a, b, c) -> a 在 [esp+0Ch]。
    unsigned char tex[48];
    BuildStub(tex, 0x0C);
    std::memcpy(reinterpret_cast<void*>(0x5A6040), tex, sizeof(tex));

    // 另外两个 hook 目标：NOP + RET，保证有改写空间。
    std::memset(reinterpret_cast<void*>(0x5A8390), 0x90, 32);
    *reinterpret_cast<unsigned char*>(0x5A8390 + 32) = 0xC3;
    std::memset(reinterpret_cast<void*>(0x5A82C0), 0x90, 32);
    *reinterpret_cast<unsigned char*>(0x5A82C0 + 32) = 0xC3;

    const HMODULE mod = LoadLibraryA("GTASABodyMorph.asi");
    std::printf("module = %p\n", mod);
    if (!mod) {
        return 4;
    }
    Sleep(2500);

    using FnCGA   = void(__cdecl*)(void**, unsigned int*, float, float, float);
    using FnBlend = void*(__cdecl*)(void*, const char*, const char*, const char*, float, float, float);
    using FnTex   = void(__cdecl*)(void*, unsigned int*, float, float, float);

    // 模拟一次重建：只有 torso(0)、hands(2)、legs(3) 有模型。
    unsigned int keys[10] = {0x1111, 0, 0x2222, 0x3333, 0, 0, 0, 0, 0, 0};
    reinterpret_cast<FnCGA>(0x5A55A0)(nullptr, keys, 0.5f, 0.5f, 0.2f);

    const auto callBlend = [](const char* label) {
        g_n = g_f = g_m = -999.0f;
        reinterpret_cast<FnBlend>(0x5A4940)(nullptr, "normal", "fat", "ripped", 0.5f, 0.5f, 0.2f);
        std::printf("%s n=%.3f f=%.3f m=%.3f\n", label, g_n, g_f, g_m);
    };

    callBlend("torso  [Thin=0.30]      expect n=0.450 f=0.350 m=0.200");
    callBlend("hands  [general]         expect n=0.400 f=0.400 m=0.200");
    callBlend("legs   [FatGain=1.2/Thin=0] expect n=0.200 f=0.600 m=0.200");
    callBlend("extra  [cursor exhausted] expect n=0.400 f=0.400 m=0.200");

    g_n = g_f = g_m = -999.0f;
    reinterpret_cast<FnTex>(0x5A6040)(nullptr, nullptr, 0.5f, 0.5f, 0.2f);
    std::printf("tex    [global]           expect n=0.400 f=0.400 m=0.200 (got n=%.3f f=%.3f m=%.3f)\n",
                g_n, g_f, g_m);

    return 0;
}
