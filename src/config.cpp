#include "config.h"

#include "log.h"

#include <windows.h>

#include <cmath>
#include <cstdlib>
#include <cstring>

ModConfig g_cfg;

const char* const kPartNames[PART_COUNT] = {
    "Torso", "Head", "Hands", "Legs", "Shoes",
    "Necklace", "Bracelet", "Glasses", "Hats", "Special"
};

namespace {

void GetIniPath(char (&path)[MAX_PATH]) {
    path[0] = '\0';

    const DWORD len = GetModuleFileNameA(nullptr, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return;
    }

    char* slash = strrchr(path, '\\');
    if (!slash) {
        path[0] = '\0';
        return;
    }

    slash[1] = '\0';
    strcat_s(path, MAX_PATH, "GTASABodyMorph.ini");
}

float ReadFloat(const char* ini, const char* section, const char* key, float def) {
    char buf[64]{};
    GetPrivateProfileStringA(section, key, "", buf, static_cast<DWORD>(sizeof(buf)), ini);
    if (buf[0] == '\0') {
        return def;
    }
    return static_cast<float>(std::atof(buf));
}

bool ReadBool(const char* ini, const char* section, const char* key, bool def) {
    return GetPrivateProfileIntA(section, key, def ? 1 : 0, ini) != 0;
}

bool Same(float a, float b) {
    return std::fabs(a - b) < 1e-6f;
}

bool IsOverridden(const PartConfig& p, const PartConfig& g) {
    return !Same(p.fatGain, g.fatGain) || !Same(p.thin, g.thin)
        || !Same(p.muscleGain, g.muscleGain) || !Same(p.muscleBias, g.muscleBias)
        || !Same(p.seamFade, g.seamFade);
}

} // namespace

void LoadConfig() {
    char ini[MAX_PATH]{};
    GetIniPath(ini);

    ModConfig c{};
    if (ini[0] != '\0') {
        c.enabled        = ReadBool(ini, "General", "Enabled", true);
        c.affectTextures = ReadBool(ini, "General", "AffectTextures", false);
        c.seamFeather    = ReadBool(ini, "General", "SeamFeather", true);

        c.global.fatGain    = ReadFloat(ini, "General", "FatGain", 1.00f);
        c.global.thin       = ReadFloat(ini, "General", "Thin", 0.20f);
        c.global.muscleGain = ReadFloat(ini, "General", "MuscleGain", 1.00f);
        c.global.muscleBias = ReadFloat(ini, "General", "MuscleBias", 0.00f);
        c.global.seamFade   = ReadFloat(ini, "General", "SeamFade", 0.12f);

        for (int p = 0; p < PART_COUNT; ++p) {
            const char* section = kPartNames[p];
            PartConfig&  part   = c.parts[p];

            part.fatGain    = ReadFloat(ini, section, "FatGain", c.global.fatGain);
            part.thin       = ReadFloat(ini, section, "Thin", c.global.thin);
            part.muscleGain = ReadFloat(ini, section, "MuscleGain", c.global.muscleGain);
            part.muscleBias = ReadFloat(ini, section, "MuscleBias", c.global.muscleBias);
            part.seamFade   = ReadFloat(ini, section, "SeamFade", c.global.seamFade);
        }
    } else {
        for (int p = 0; p < PART_COUNT; ++p) {
            c.parts[p] = c.global;
        }
    }

    g_cfg = c;

    Log("config: enabled=%d textures=%d seamFeather=%d ini=%s",
        c.enabled ? 1 : 0, c.affectTextures ? 1 : 0, c.seamFeather ? 1 : 0, ini[0] ? ini : "<none>");
    Log("  [General] fatGain=%.3f thin=%.3f muscleGain=%.3f muscleBias=%.3f seamFade=%.3f",
        c.global.fatGain, c.global.thin, c.global.muscleGain, c.global.muscleBias, c.global.seamFade);

    for (int p = 0; p < PART_COUNT; ++p) {
        if (IsOverridden(c.parts[p], c.global)) {
            Log("  [%s] fatGain=%.3f thin=%.3f muscleGain=%.3f muscleBias=%.3f seamFade=%.3f",
                kPartNames[p], c.parts[p].fatGain, c.parts[p].thin,
                c.parts[p].muscleGain, c.parts[p].muscleBias, c.parts[p].seamFade);
        }
    }
}
