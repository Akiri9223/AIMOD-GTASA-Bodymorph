#pragma once

// 与 CPedClothesDesc::m_anModelKeys 的下标一致
enum eClothesPart {
    PART_TORSO = 0,
    PART_HEAD,
    PART_HANDS,
    PART_LEGS,
    PART_SHOES,
    PART_NECKLACE,
    PART_BRACELET,
    PART_GLASSES,
    PART_HATS,
    PART_SPECIAL,
    PART_COUNT
};

struct PartConfig {
    float fatGain    = 1.00f;  // 胖端增益：fat=1 时输出 fatGain
    float thin       = 0.20f;  // 瘦端下压：fat=0 时输出 -thin，fat=1 时衰减为 0
    float muscleGain = 1.00f;
    float muscleBias = 0.00f;
    float seamFade   = 0.12f;  // 接缝羽化带宽；0 = 该部位不羽化
};

struct ModConfig {
    bool       enabled        = true;
    bool       affectTextures = false;
    bool       seamFeather    = true;   // 接缝羽化总开关
    PartConfig global;                  // [General] 里的默认值
    PartConfig parts[PART_COUNT];       // 每个部位的覆盖值
};

extern ModConfig g_cfg;

// ini 里每个部位对应的 section 名
extern const char* const kPartNames[PART_COUNT];

// 从 exe 目录的 GTASABodyMorph.ini 读取配置；文件不存在时使用默认值。
void LoadConfig();
