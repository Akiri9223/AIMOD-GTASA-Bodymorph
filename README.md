<img width="1920" height="1080" alt="Screenshot 2026-11-28 15-57-09" src="https://github.com/user-attachments/assets/8395fe09-c0bb-41df-b56c-e2332ab17d35" /># GTASABodyMorph

> 不改任何 DFF，通过运行时重映射 CJ 衣服网格的 `normal / fat / ripped` 混合权重，
> 让瘦 CJ 更瘦、胖 CJ 更胖、肌肉 CJ 更壮；支持按部位单独调节和接缝羽化。

GTA San Andreas 里 CJ 的体型不是运行时形态键，而是重建模型时把每件衣服自带的三套网格
（`normal`、`fat`、`ripped`）按一组全局权重烘焙成一套。原版权重被限制在 `[0,1]`，
所以最多只能到“原版最胖/最瘦”。本 mod 在混合前重映射权重，允许负权重和大于 1 的权重，
从而在**不修改任何模型**的前提下把体型往两端外推。

# 截图

<img width="1920" height="1080" alt="Screenshot 2026-11-28 15-53-57" src="https://github.com/user-attachments/assets/e13b9700-cb2f-4789-a162-3a0a052fe736" />
<img width="1920" height="1080" alt="Screenshot 2026-11-28 15-54-07" src="https://github.com/user-attachments/assets/bd3e35c7-d2d7-4881-b16b-38c65efe8cf5" />
<img width="1920" height="1080" alt="Screenshot 2026-11-28 15-54-28" src="https://github.com/user-attachments/assets/640d5a5c-7f5d-4ea5-ad26-9b7887ade159" />
<img width="1920" height="1080" alt="Screenshot 2026-11-28 15-54-56" src="https://github.com/user-attachments/assets/34debe31-a942-4a08-a721-0c4591284265" />
<img width="1920" height="1080" alt="Screenshot 2026-11-28 15-53-57" src="https://github.com/user-attachments/assets/6cd57f5f-444e-4db6-860c-90e27d5240f2" />
<img width="1920" height="1080" alt="Screenshot 2026-11-28 15-54-07" src="https://github.com/user-attachments/assets/7d3d5b92-bcec-4f14-b106-470fe21a8d65" />
<img width="1920" height="1080" alt="Screenshot 2026-11-28 15-54-28" src="https://github.com/user-attachments/assets/db4b02a8-866a-4c9d-a366-f2a653ebed57" />
<img width="1920" height="1080" alt="Screenshot 2026-11-28 15-54-56" src="https://github.com/user-attachments/assets/edb3d9c4-1427-4bf1-ab69-33241f4974ba" />
<img width="1920" height="1080" alt="Screenshot 2026-11-28 15-57-09" src="https://github.com/user-attachments/assets/c9395a9a-e423-43b1-998a-d91829ad18f9" />



## 特性

- **不需要改模型**：所有带 `normal/fat/ripped` 三套网格的衣服统一生效，包括大部分自定义服装
- **10 个部位独立配置**：`Torso / Head / Hands / Legs / Shoes / Necklace / Bracelet / Glasses / Hats / Special`
- **瘦端、胖端、肌肉端分开控制**：`Thin`、`FatGain`、`MuscleGain`
- **接缝羽化**：腰、脖子、脚踝处自动淡出，避免上下身错位
- **INI 热重载**：改完按 `F10` 立即重建，不用重启游戏
- **日志**：`GTASABodyMorph.log`，出问题可直接定位

## 原理

每件衣服的 clump 里都有三套网格：`normal`、`fat`、`ripped`。游戏重建玩家模型时调用
`CClothesBuilder::ConstructGeometryArray` → `BlendGeometry`：

```
v = n·N + f·F + m·R      (n + f + m = 1)
```

原版把 `f`、`m` clamp 在 `[0,1]`。本 mod hook `BlendGeometry`，在进入原函数前重映射：

```
f' = f · FatGain − Thin · (1 − f)
m' = m · MuscleGain − MuscleBias
n' = 1 − f' − m'
```

`Thin` 只在瘦端生效（`f=0` 时输出 `−Thin`，`f=1` 时衰减为 0），因此两头可以独立调。
权重是全局的，所以改一处就会影响所有衣服和身体部位。

**按部位**：`ConstructGeometryArray` 内部每个部位调用一次 `BlendGeometry`，本 mod 按调用
顺序对齐部位下标，套用各部位自己的系数。

**接缝羽化**：`torso` 和 `legs` 是独立网格，腰线两侧各有一圈位置重合但互不相连的顶点。
羽化按顶点高度把“相对 `[General]` 基准形状的额外变形”淡出到 0：

```
B = [General] 权重混合出的形状
P = 该部位权重混合出的形状
v = B + fade(z) · (P − B)
```

接缝处 `fade=0`，两侧都回到同一个 `B`，于是重新贴合；离开接缝一个带宽后恢复成 `P`。

## 兼容性

| 项目 | 要求 |
| --- | --- |
| 游戏版本 | GTA San Andreas **1.0 US**（exe 基址 `0x400000`） |
| 位数 | 32 位 |
| 依赖 | 已安装 ASI Loader（Silent's ASI Loader、ModLoader 等） |
| 系统 | Windows |

其他 exe 版本（Steam 3.0、1.01、决定版等）地址不同，mod 会在日志里报错并拒绝安装 hook。

## 安装

1. 给游戏装好 ASI Loader。
2. 从 [Releases](../../releases) 下载 `GTASABodyMorph.asi`；仓库里的
   `dist/GTASABodyMorph.ini` 是默认配置，可以直接用。
3. 把两个文件放到 `gta_sa.exe` 同级目录。
4. 启动游戏，读取存档。
5. 按 `F10` 重建一次玩家模型。
6. 打开游戏目录的 `GTASABodyMorph.log`，确认出现：

```
geometry hook: OK
blend hook: OK (per-part enabled)
game-process hook: OK
part Torso: seam feather band=0.120
```

## 使用

- 换衣服、体型数值（fat/muscle）变化时，游戏会自动重建，新权重随即生效。
- 改完 `GTASABodyMorph.ini` 后按 **F10**：重新读取配置 + 强制重建一次。
- 重建会重新加载衣服模型，可能有短暂卡顿，不要每帧触发。

> `FatGain` 只在 fat 权重 > 0 时起作用（fat stat 高于 200）。
> 如果你的 CJ 很瘦、想直接让某一端变胖，用负的 `Thin`，例如 `[Legs] Thin=-0.20`。

## 配置

`GTASABodyMorph.ini` 结构：

```ini
[General]
Enabled=1
FatGain=1.00
Thin=0.20
MuscleGain=1.00
MuscleBias=0.00
AffectTextures=0
SeamFeather=1
SeamFade=0.12

[Torso]
FatGain=1.00
Thin=0.20
MuscleGain=1.00
MuscleBias=0.00
SeamFade=0.12
```

### 参数

| 参数 | 作用 |
| --- | --- |
| `Enabled` | `0` 关闭整个 mod（完全使用原版权重） |
| `FatGain` | 胖端增益，`f=1` 时输出该值；`>1` 更胖 |
| `Thin` | 瘦端下压量，`f=0` 时输出 `−Thin`；越大越瘦，负值会让瘦端变胖 |
| `MuscleGain` | `ripped` 方向增益；`>1` 更壮 |
| `MuscleBias` | 肌肉方向的统一偏置 |
| `SeamFade` | 接缝羽化带宽；`0` = 该部位不羽化 |
| `SeamFeather` | 羽化总开关（只在 `[General]`） |
| `AffectTextures` | 是否连身体贴图混合一起外推（可能出现颜色异常，默认关） |

### 部位

| 下标 | section | 默认羽化边 |
| --- | --- | --- |
| 0 | `Torso` | 腰 + 脖子 |
| 1 | `Head` | 脖子 |
| 2 | `Hands` | 不羽化 |
| 3 | `Legs` | 腰 + 脚踝 |
| 4 | `Shoes` | 脚踝 |
| 5 | `Necklace` | 不羽化 |
| 6 | `Bracelet` | 不羽化 |
| 7 | `Glasses` | 不羽化 |
| 8 | `Hats` | 不羽化 |
| 9 | `Special` | 不羽化 |

### 示例

只把最瘦端再压瘦（胖端不变）：

```ini
[General]
FatGain=1.00
Thin=0.20
```

瘦端和胖端同时放大：

```ini
[General]
FatGain=1.40
Thin=0.30
```

只改腿：让瘦状态下的腿更粗（负 `Thin`）：

```ini
[Legs]
Thin=-0.20
```

腰部接缝明显时，加大羽化带宽：

```ini
[Torso]
SeamFade=0.20
[Legs]
SeamFade=0.20
```

## 日志与排错

日志固定写在 exe 目录的 `GTASABodyMorph.log`。

| 日志 | 含义 |
| --- | --- |
| `image base is ... expected 0x00400000` | 不是 1.0 US，mod 不会装 hook |
| `prologue mismatch ...` | exe 版本不对，或已被其他 mod hook |
| `blend hook: FAILED` | 逐部位失效，退回全局权重 |
| `game-process hook: FAILED` | F10 不可用（地址不对） |
| `seam feather skipped (geometry unavailable)` | 读取源网格失败，该部位不羽化 |
| `seam feather band=...` | 羽化已生效 |

常见问题：

- **按 F10 没反应**：先看日志有没有 `F10 pressed`。没有的话，确认游戏窗口在前台、没有开
  输入法；仍然不行请带日志反馈。
- **腰还是分开**：先确认 `[Torso]` / `[Legs]` 的 `SeamFade` 不是 0，再把带宽加到
  `0.20` 左右；如果仍不行，说明两侧接缝平面不一致，需要进一步调整。
- **崩溃**：先移除 `GTASABodyMorph.asi` 确认是否本 mod；日志最后一行为准。

## 从源码构建

需要 Visual Studio 2022/2026 Build Tools（**x86 工具链**）和 CMake ≥ 3.20：

```bat
cmake -S . -B build -G "Visual Studio 18 2026" -A Win32
cmake --build build --config Release
```

生成 `dist/GTASABodyMorph.asi`。

只有 VS2022 时把生成器换成 `"Visual Studio 17 2022"`。

`third_party/safetyhook` 来自 plugin-sdk 附带的 SafetyHook（含 Zydis 解码器），
其 `Zydis.c` 是体积较大的 amalgamation，仓库里大部分体积来自它。

## 项目结构

```
GTASABodyMorph/
├─ src/
│  ├─ main.cpp          hook、权重重映射、接缝羽化
│  ├─ config.cpp/.h     INI 解析
│  └─ log.cpp/.h        日志
├─ third_party/safetyhook/   SafetyHook + Zydis（含 LICENSE）
├─ tools/               开发/验证工具（伪宿主测试、PE 探测）
├─ dist/
│  └─ GTASABodyMorph.ini    默认配置（asi 走 Release）
├─ CMakeLists.txt
└─ README.md
```

## 技术细节

1.0 US 地址（x86）：

| 地址 | 符号 | 用途 |
| --- | --- | --- |
| `0x5A55A0` | `CClothesBuilder::ConstructGeometryArray` | 记录本次参与 blend 的部位 |
| `0x5A4940` | `CClothesBuilder::BlendGeometry`（3 路） | 逐部位重映射权重 |
| `0x5A6040` | `CClothesBuilder::ConstructTextures` | 可选贴图外推 |
| `0x5A8390` | `CClothes::RebuildPlayerIfNeeded` | 记录玩家指针 |
| `0x5A82C0` | `CClothes::RebuildPlayer` | F10 强制重建 |
| `0x53BEE0` | `CGame::Process` | 每帧轮询 F10 |
| `0x5A4810` | `GetAtomicWithName` | 取 normal/fat/ripped atomic |

RenderWare 3.7 关键偏移：

```
RpAtomic::geometry          +0x18   (RwObject 含 parent，共 8 字节)
RpGeometry::numVertices     +0x14
RpGeometry::morphTarget     +0x5C
RpMorphTarget::verts        +0x14
RpMorphTarget::normals      +0x18
```

`tools/test_host.cpp` 是一个 32 位伪宿主：以 `0x400000` 为基址伪造上述函数桩，
加载 ASI 后模拟一次重建，用来验证逐部位权重和 hook 跳板是否正常。

## 已知限制

1. **只支持 1.0 US**，其他版本需自行移植地址。
2. **只影响玩家**，其他 ped 不走衣服重建流程。
3. **是烘焙式重建**：改权重不会逐帧平滑变化，需要一次重建。
4. **没有真正的“瘦”网格**：比 `normal` 更瘦是负权重外推，`-0.2 ~ -0.3` 以外容易出现塌陷、穿插、光照异常。
5. **按部位只到 slot 级**（10 个），不能只改 `Torso` 里的肚子而让胸口不变。
6. **`Hands` 和饰品不羽化**（手腕接缝沿 X 轴，当前按 Z 高度计算）。
7. 过场模型走同一条构建路径，过场里的 CJ 也会一起变化。
8. 修改体型不改变碰撞模型和动画组（fat/muscular 动画仍由 stats 决定）。

## 致谢

- [gta-reversed](https://github.com/gta-reversed/gta-reversed)：函数地址、结构体与衣服混合逻辑的逆向资料
- [plugin-sdk](https://github.com/DK22Pac/plugin-sdk)：附带的 SafetyHook / Zydis
- [Zydis](https://github.com/zyantific/zydis)：x86 指令解码
- GTA 模组社区

## License

本仓库代码尚未指定开源许可证。`third_party/safetyhook` 保留其原始许可证，
见 `third_party/safetyhook/LICENSE.txt`。如果你打算以 MIT 等方式开源，请自行添加 LICENSE 文件。

---

## English quick start

GTA SA 1.0 US only. Drop `GTASABodyMorph.asi` and `GTASABodyMorph.ini` next to
`gta_sa.exe` (ASI Loader required), load a save, press `F10`. Tune the INI and press
`F10` again to rebuild; check `GTASABodyMorph.log` for hook status.
