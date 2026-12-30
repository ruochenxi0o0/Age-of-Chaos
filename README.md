[README.md](https://github.com/user-attachments/files/37003098/README.md)
# 乱纪·七响 · Luanji: Seven Echoes

极简俯视角 PVE 射击小游戏 —— **单文件 Windows 桌面 exe，纯 C++17 + Win32**，无网页、无游戏引擎、无素材文件、无额外运行库。

> 齿轮咬合符箓，霓虹照见残印 —— 七波乱象，一轮到底。

![标题画面](docs/screenshots/title.png)

| 战斗（前期） | 后期（第 7 波） |
|---|---|
| ![战斗画面](docs/screenshots/play.png) | ![第 7 波](docs/screenshots/wave7.png) |

![通关结算](docs/screenshots/victory.png)

## 立即游玩

1. 打开本仓库的 **Releases（发行版）** 页面，下载最新版本的 `Luanji-Seven-Echoes-v1.0-win64.zip`。
2. 解压 ZIP（内含 `PVEShooter.exe`、`README.txt`、`SHA256SUMS.txt`，全部解压到普通文件夹即可）。
3. 双击 `PVEShooter.exe` 开始游戏：无需安装、无需联网、无需管理员权限，也不写注册表或存档。

**系统要求**：Windows 10 / 11（x64）。不支持 32 位系统或更老的 Windows。需要可用鼠标和键盘。

### 关于 v1.0 的签名与 SmartScreen 提示

- 当前 v1.0 的 `PVEShooter.exe` 带有 **本机自签名开发证书** 的 Authenticode 签名（`CN=Luanji Seven Echoes Local Dev`，SHA-256 摘要并带时间戳）。它**不是**商业 CA 证书，也没有在别的电脑上被信任。
- 在另一台电脑上首次运行从网络下载的 exe，可能看到 Microsoft Defender SmartScreen 的「Windows 已保护你的电脑」提示，发布者显示为未知/不受信任。请点 **「更多信息」→「仍要运行」**；如果解压前对 ZIP 属性勾选了「解除锁定」，提示通常会减少或消失（见压缩包内 `README.txt` 的详细步骤）。**不建议**为了运行游戏而关闭杀毒软件或整个实时防护。
- 你也可以核对下载到的 ZIP 的 SHA-256（`Get-FileHash <zip> -Algorithm SHA256` 或 `certutil -hashfile <zip> SHA256`）：

  ```text
  v1.0  Luanji-Seven-Echoes-v1.0-win64.zip
  62A878C4A0B01AEB655CB308401B374D7778B000D3AF0D937435FFB095C2C10F
  ```

- 自行从源码构建出的 exe **不带任何签名**（仓库不包含证书与私钥）。

## 操作

| 操作 | 按键 |
|---|---|
| 移动 | `W A S D` 或方向键 |
| 瞄准 | 鼠标 |
| 射击（按住连射） | 鼠标左键 / `空格` |
| 暂停 / 继续 | `P` 或 `Esc` |
| 重新开始 | `R`（暂停中、结算画面） |
| 静音切换 | `M` |
| 全屏切换 | `F11` |
| 退出 | 结算画面按 `Esc`，或点窗口关闭按钮 |

游戏窗口需要保持在前台；窗口失焦时会自动松开按键与鼠标。逻辑分辨率为 1024×640，`F11` 全屏时按 16:10 等比放大居中（多余区域留黑边）。

## 玩法

- **7 波俯视角竞技场生存**：没有固定关卡脚本。每波敌人编成、出场顺序、出场时机、出生位置都由随机种子生成，**每局不同**。
- **5 种敌人**（越往后每波可出现的种类池越全）：

| 敌人 | 行为 | 定位 |
|---|---|---|
| 锈徒 | 沿弧线贴身追击 | 基础杂兵，数量多 |
| 机弩 | 保持中距离侧移，蓄力后发射弹丸 | 远程压制 |
| 刹影 | 蓄力后直线突进 | 高机动刺客，接触伤害高 |
| 分形母 | 缓慢逼近，死亡时分裂成两只子体 | 数量膨胀、经验多 |
| 瓮城铁卫 | 高血量，靠近后释放范围震波 | 重装精英，强迫走位 |

- **随机精英**：部分敌人每局随机晋升为精英（更大、更硬、伤害更高，击杀经验 ×2.2）；第 7 波必定至少 2 只精英。
- **随机「乱象」修正**（第 3 波起 72% 概率出现一个，每局随机）：疾（敌速 +15%）、炽（敌方弹速与攻势 +25%）、繁（敌潮 +20%）、寂（无修正）。
- **单一经验池 → 武器自动升三阶**：击杀敌人获得经验，经验自动累积并自动进阶，无需手动选择技能或拾取道具：

| 阶段 | 武器 | 特性 |
|---|---|---|
| T1 | 残响 · 单发 | 单发稳定点射 |
| T2（累计 150 经验） | 机括 · 连发 | 射速大幅提升 |
| T3（累计 520 经验） | 崩世 · 散射 | 每次三发扇形散射 |

- **生存**：玩家 100 生命；受击后有 0.75 秒无敌时间；每清完一波回复 6 生命；生命归零即失败。
- **结算**：胜利 / 失败都会显示通关波次、击杀、精英击杀、得分、用时、命中率、最终武器、累计承伤；按 `R` 立即重开。

### 难度曲线

- **前期（第 1–2 波）**：只有基础兵与机弩，无「乱象」修正，容易上手。
- **中期（第 3–4 波）**：全部兵种陆续解锁，乱象开始出现，压力自然上升。
- **后期（第 5–7 波）**：威胁点预算、敌人血量/伤害随波次递增，精英变多；第 7 波必带至少 2 只精英与大量敌人，完整通关需要熟练走位与目标优先级判断（先清机弩/刹影，风筝铁卫，控制分形母分裂位置）。
- 单局约 2–3 分钟；随机种子保证每次敌人配置、精英和乱象修正都不同。

## 美术与音频

- **美术**：全部由代码实时绘制到 32bpp 软件画布，再经 GDI 呈现：齿轮、铜钱、符箓/卦象线条、霓虹故障字、暗角与 CRT 扫描线；近代东方符箓与齿轮朋克/霓虹数字感混搭。中文字体取自系统自带的 Microsoft YaHei UI（不随包分发字体）。
- **音频**：开火、命中、击杀、受击、升阶、波次、清波、敌方开火、刹影蓄力、铁卫震波、胜利、失败、UI、出生等音效全部由代码实时合成波形，经 `winmm` 的 `waveOut` 播放。没有任何 wav / mp3 / png 资源文件（上图的截图除外，它们只是文档用图）。

## 从源码构建

需要 [Zig](https://ziglang.org/download/) 0.14.x（单文件工具链即可，不需要 Visual Studio 或 Windows SDK）。开发与验证使用的版本是 Zig 0.14.1。

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
# 或指定 zig 可执行文件路径：
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Zig "C:\path\to\zig.exe"
```

- 脚本会依次查找 `-Zig` 参数、`ZIG` 环境变量、`PATH` 中的 `zig`，以及几个常见安装位置（`%USERPROFILE%\zig`、`%LOCALAPPDATA%\zig`、`C:\zig` 等）。
- 构建产物为 `dist\PVEShooter.exe`（未签名，约 0.55 MB）。`.gitignore` 已忽略 `dist/` 与 `.zig-cache/`。
- `build.ps1` 为纯 ASCII，兼容 Windows PowerShell 5.1 与 PowerShell 7；需要绕过默认执行策略时使用上面的 `-ExecutionPolicy Bypass`。

等价的手动命令（cmd 语法）：

```bat
zig c++ -target x86_64-windows-gnu -O2 -static -std=c++17 ^
  -Wl,--subsystem,windows -Wl,--entry=mainCRTStartup ^
  src\main.cpp src\game.cpp src\render.cpp src\audio.cpp -o dist\PVEShooter.exe ^
  -luser32 -lgdi32 -lwinmm
```

> 程序没有使用 `WinMain`，而是 `main` + `mainCRTStartup` 入口，因此无需链接 `-lmingw32` 等额外库；`-static` 确保运行时静态链接，不依赖额外的编译器运行库 DLL。游戏本体只链接 Windows 系统库（user32、gdi32、winmm）与系统 UCRT。

## 项目结构

```text
.
├─ README.md
├─ LICENSE                    MIT 许可证
├─ build.ps1                  构建脚本（Zig c++）
├─ .gitignore
├─ src/                       全部源代码（纯 C++17 + Win32，无第三方库）
│  ├─ common.h                基础类型、数学、哈希
│  ├─ game.h                  数值 / 枚举 / 实体定义与接口
│  ├─ render.h                画布与 GDI 渲染接口
│  ├─ audio.h                 winmm 合成音效接口
│  ├─ game.cpp                模拟核心：波次导演、敌人 AI、子弹、碰撞、经验与状态机
│  ├─ render.cpp              软件画布、世界绘制、HUD、标题与结算、后期效果、GDI 文字
│  ├─ audio.cpp               实时波形合成与音频线程
│  └─ main.cpp                窗口与消息循环、主循环、自测入口
└─ docs/screenshots/          本文档使用的游戏截图
```

## 内置自动化入口（开发 / 回归用）

程序带有不显示在界面上的命令行测试模式，方便改代码后做回归；不影响正常游玩：

| 命令 | 作用 |
|---|---|
| `PVEShooter.exe --selftest report.txt` | 29 项逻辑自检（波次导演确定性/预算/解锁/多样性、武器阶段、经验、各敌人行为、受击与无敌帧、波次推进与胜利、12 个种子的 bot 全流程模拟），写报告并以失败数作为退出码 |
| `PVEShooter.exe --uitest report.txt` | 真实窗口 + 消息循环的自动化输入测试（15 项）：回车开始、按住 D 移动、左键开火、P 暂停冻结/恢复、M 静音切换、F11 全屏切换（含全屏离屏整帧缓冲校验）、致死进失败、R 重开、Esc 退出、音频设备初始化 |
| `PVEShooter.exe --simulate <seed> <maxSeconds> out.json` | 用离线 bot 跑整局并输出结果 JSON，用于平衡抽样 |
| `PVEShooter.exe --shot <title\|play\|pause\|wave5\|wave7\|victory\|defeat> out.bmp [seed]` | 通过真实渲染管线生成指定画面的 BMP 截图 |

> 说明：发布版 exe 面向玩家时不需要这些参数；`--uitest` 需要能创建真实窗口的桌面环境。ZIP 内的 exe 已重新打包为签名版，哈希与 `build.ps1` 现场编译出的未签名 exe 不同，这是正常现象。

## 已知事项与限制

- 逻辑分辨率固定 1024×640；`F11` 全屏为离屏整帧合成后一次性呈现，并限制约 60 Hz 重绘。
- 需要系统字体 Microsoft YaHei UI 才能得到设计的界面效果。
- 音频依赖系统默认输出设备；没有可用音频设备时游戏仍可运行，只是无声。
- 当前版本无自定义图标与 Windows 版本资源（exe 显示为默认程序图标，文件属性里没有版本页）；仅支持键鼠，不支持手柄。
- 不联网、不写注册表、不写配置或存档、不产生后台进程。
- v1.0 发布用的 exe 是自签名版本（原因与处理见上文「签名与 SmartScreen 提示」）；从源码重新构建不会得到同样的签名。

## 许可证

本项目以 [MIT License](LICENSE) 开源。游戏代码不包含任何第三方库；构建时使用的 Zig 编译器由用户自行安装，遵循其自身许可证；界面中文使用系统字体，未随项目分发字体文件。
