# 《余光计划：最后一束光》 v1.3.0

**Project Afterglow** · 余光计划小组（第 17 组）· 刘科阳（负责人）

一款 Windows PC 上的第一人称 3D 光路解谜游戏。废置的空间能源实验室只剩应急电力，一台约 24 厘米高的维修机器人必须攀上实验台、找回晶体、调整镜面，用仅剩的一束光重新点亮空间能源网络。

## 立即游玩

- [下载页](https://prisdvl.github.io/Afterglow/)
- [GitHub Releases](https://github.com/Prisdvl/Afterglow/releases/tag/v1.3.0)
- 安装版：`Afterglow_Setup_v1.3.0.exe`（按当前用户安装，无需管理员权限；随游戏提供 VC++ x64 运行库，创建开始菜单与桌面快捷方式）
- 免安装版：`Afterglow_Portable_v1.3.0.zip`（解压后运行 `Afterglow_v1.3.0_Portable/Afterglow.exe`）
- 支持系统：Windows 10 / 11 x64，支持 DirectX 12 的显卡
- 未签名个人作品：首次运行时 Windows SmartScreen 可能要求确认，点击「更多信息 → 仍要运行」即可
- 存档、评级与画质设置保存在 `%LOCALAPPDATA%\Afterglow\Saved`

## 操作

| 操作 | 按键 |
| --- | --- |
| 移动、转向 | WASD、鼠标 |
| 跳跃 | 空格 |
| 阅读日志、开箱、拾取、安装晶体、旋转镜面、启动常亮光源 | 看向目标后按 E |
| 开火（拿到武器后） | 鼠标左键 |
| 降低 / 提高鼠标灵敏度 | `[` / `]` |
| 提示 / 镜面复位 | H / Ctrl+H |
| 短冲刺 / 战术技能 / 滑铲 | F / Q / Ctrl |
| 道具栏 / 检视 / 电池 / 换弹 | 1–3 / T / 4 / R |
| 暂停、重来本关 | Esc 打开菜单 |

## v1.3.0 内容

### 三个关卡与流转

1. **夜班工坊（LAB 01）** — 原第一关。攀上实验台，从补给箱取得 115 号晶体，安装到紫色插槽，转动镜面完成光路。
2. **低温样本库（LAB 02）** — 精英护卫掉落晶体，两座接收器等待重启。顶部镜面决定光束去西侧还是东侧接收器；沿冰蓝色台阶攀上工作台，保持发射器开启，转动镜面依次点亮两个接收器。
3. **主控信号塔（LAB 03）** — 六面反射镜、两颗晶体、两座接收器，并提高蟹潮波次强度。北侧与南侧各有一条光路，最后一关通关后进入终章结算与结局独白。

- 每关都有独立的关卡配置：光源、接收器、晶体、镜位与初始朝向、出生点、门、蟹潮刷新点、提示、独白与通关评级阈值。
- 通关后结算界面显示用时、能量余量、评级，并可进入下一关；第 3 关显示终章结局独白。
- 关卡数据与地图映射位于 `Source/Afterglow/Private/AfterglowLevels.cpp`、`Source/Afterglow/Private/AfterglowActorMap.inl`，打包地图在 `Config/DefaultGame.ini` 的 `MapsToCook` 中登记。

### 真正的菜单与存档

- **主菜单**：开始游戏、继续游戏、三个关卡的关卡选择、退出游戏。
- **暂停菜单（Esc）**：继续、重来本关、鼠标灵敏度（8 档，− / + 调整）、返回主菜单、退出游戏。
- **通关结算**：用时、能量余量、S/A/B 评级、下一关 / 重玩本关 / 返回主菜单；终章显示结局文字。
- **本地存档**：`UAfterglowSaveGame` 记录解锁关卡、当前关卡、各关最佳用时与评级、已完成状态以及鼠标灵敏度，写入 `AfterglowProgress` 存档槽。

## 解法参考

<details>
<summary>夜班工坊</summary>

从初始状态旋转 1 号和 3 号镜。光路依次经过发射器、1 号镜、2 号镜、晶体、3 号镜、4 号镜和接收器，能量变化为 `4 → 3 → 2 → 4 → 3 → 2`。

</details>

<details>
<summary>低温样本库</summary>

晶体安装在北侧插槽。把顶部镜面转向一侧，使光束抵达第一座接收器；再把它转向另一侧，点亮第二座接收器。两座接收器都会保持点亮。

</details>

<details>
<summary>主控信号塔</summary>

击败两名精英，每名掉落一颗晶体。在台面靠近空槽按 E 装入晶体。初始状态旋转 2 号镜，启动发射器，等北侧亮起后再转动 1、2 号镜。击败巨蟹后，与出口旁的检修镜互动。

</details>

## 自测

安装版或免安装版都可以在命令行运行内建自测（无需编辑器）：

```powershell
# 第 1 关：47 项
Afterglow.exe -AfterglowSelfTest -windowed -ResX=640 -ResY=360 -NoSplash

# 第 2 关：38 项
Afterglow.exe -AfterglowTestMap=/Game/Maps/AfterglowLevel2 -AfterglowSelfTest -windowed -ResX=640 -ResY=360 -NoSplash

# 第 3 关：51 项
Afterglow.exe -AfterglowTestMap=/Game/Maps/AfterglowLevel3 -AfterglowSelfTest -windowed -ResX=640 -ResY=360 -NoSplash
```

结果写入 `%LOCALAPPDATA%\Afterglow\Saved\`：

- `AfterglowCppSelfTest.txt` → `AFTERGLOW_CPP_VALIDATED 47/47`
- `AfterglowCppSelfTest_L2.txt` → `AFTERGLOW_CPP_VALIDATED 38/38 level=2`
- `AfterglowCppSelfTest_L3.txt` → `AFTERGLOW_CPP_VALIDATED 51/51 level=3`

## 从源码构建

需要 Windows x64、Unreal Engine 5.8、Visual Studio 2022 C++ 工具链和已编译的 Development Editor 模块。建议从英文路径执行 Shipping 构建，避免 MSVC 预编译头路径编码错误。

```powershell
# 1. Shipping 打包（输出到项目上两级目录的 AfterglowBuild\Windows）
.\package_windows.bat

# 2. 生成安装包、免安装 zip 和 SHA-256 清单
.\installer\make_release.ps1 -StageDir ..\..\AfterglowBuild\Windows -InnoCompiler "C:\path\to\ISCC.exe" -OutputDir ..\..\AfterglowRelease
```

- `package_windows.bat` 使用 `UE_ROOT`（默认 `E:/Epic Games/UE_5.8`），调用 `RunUAT.bat BuildCookRun`，构建并 Cook 三张地图。
- 安装脚本 `installer/AfterglowSetup.iss` 会打包 Shipping 目录及其中的应用本地运行库，输出 `Afterglow_Setup_v1.3.0.exe`。
- 免安装 zip 由 Shipping 目录压缩生成，顶层目录为 `Afterglow_v1.3.0_Portable`。

## 工程结构

| 路径 | 用途 |
| --- | --- |
| `Source/Afterglow/Public/AfterglowCore.h` / `Private/AfterglowCore.cpp` | 光路、光源、接收器、晶体、运动规则 |
| `Source/Afterglow/Public/AfterglowLevels.h` / `Private/AfterglowLevels.cpp` | 三关配置、多目标光路追踪、评级与菜单流转请求 |
| `Source/Afterglow/Private/AfterglowWorkshop.cpp` | 会话、输入、交互、HUD、通关、菜单流程、存档与自测 |
| `Source/Afterglow/Private/AfterglowParts.cpp` | 武器、弹道、蟹潮、独白、补给箱 |
| `Source/Afterglow/Private/AfterglowNav.cpp` | 蟹怪寻路与波次 |
| `Source/Afterglow/Private/AfterglowMenu.cpp` | 主菜单 / 暂停 / 结算 Slate 界面 |
| `Source/Afterglow/Public/AfterglowSaveGame.h` | 本地进度存档 |
| `Source/Afterglow/Private/AfterglowActorMap.inl` | Shipping 下去掉 Actor Label 后的对象映射 |
| `Config/DefaultGame.ini` | 版本、打包地图、Cook 目录、字体 staging |
| `Content/Maps/AfterglowNightWatchExterior.umap` | 第 1 关「夜班工坊」 |
| `Content/Maps/AfterglowLevel2.umap` | 第 2 关「低温样本库」 |
| `Content/Maps/AfterglowLevel3.umap` | 第 3 关「主控信号塔」 |
| `Content/UI/Fonts/DroidSansFallback.ttf` | 中文界面字体（随包发布） |
| `installer/AfterglowSetup.iss` | Inno Setup 安装脚本 |
| `package_windows.bat` | Shipping 一键打包脚本 |

## 制作与致谢

- 概念与设计：余光计划小组（第 17 组）
- 负责人：刘科阳
- 引擎：Unreal Engine 5.8
- 部分场景素材来自 Fab / Epic Games 内容库，具体许可见工程内相应资产的 `NOTICES` 与许可文件。
