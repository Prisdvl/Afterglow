# 《余光计划：最后一束光》

**Project Afterglow** · 余光计划小组（第 17 组）· 刘科阳（负责人）

一款 Windows PC 上的第一人称 3D 光路解谜游戏。废置的空间能源实验室只剩应急电力，一台约 24 厘米高的维修机器人必须攀上实验台，找回晶体，用仅剩的一束光给出口供电。

## 主工作关卡

今后的关卡布置、玩法联调和试玩以 **`/Game/Maps/AfterglowNightWatchExterior`** 为准。项目启动和默认验证均指向该关卡。

- UE 地图资产位于 [Content/Maps/AfterglowNightWatchExterior.umap](Content/Maps/AfterglowNightWatchExterior.umap)。
- [DefaultEngine.ini](Config/DefaultEngine.ini) 中的 `EditorStartupMap` 和 `GameDefaultMap` 已指向这张地图。
- `AfterglowNightWatchDressed`、`AfterglowNightWatch`、`AfterglowWorkshop`、`AfterglowLab` 依次是布置版、夜班早期版、第一人称灰盒和斜俯视原型，留作历史参考。

## 打开与试玩

在 UE 5.7 中打开 [Afterglow.uproject](Afterglow.uproject)，确认当前地图是 `AfterglowNightWatchExterior`。如果编辑器已打开另一张地图，在内容浏览器的 `Content/Maps` 中双击主关卡。点击「播放 → 选中视口」，再点击游戏画面捕获鼠标。

| 操作 | 按键 |
| --- | --- |
| 移动、转向 | WASD、鼠标 |
| 跳跃 | 空格 |
| 阅读日志、开箱、拾取、安装、旋转镜面、试射 | 看向目标后按 E |
| 降低或提高鼠标灵敏度 | `[`、`]` |
| 当前阶段提示、重玩 | H、R |
| 停止编辑器试玩 | Esc |

- **UE 编辑器 PIE**：玩法由 `Content/Python` 驱动（`init_unreal.py` 注册 Slate tick），用于布置与 `validate_workshop.py` 校验；启动参数加 `-AfterglowCpp` 可在编辑器内改用 C++ 运行时对照。
- **Windows 独立版**：`Source/Afterglow` C++ 模块实现了同一套完整玩法（`AfterglowCore` 光路与运动、`AfterglowNav` 蟹怪寻路与波次、`AfterglowParts` 战斗 / HUD / 独白 / 补给箱 / 弹道、`AfterglowWorkshop` 会话与交互），打包后的 `Afterglow.exe` 无需编辑器或 Python 即可独立游玩。关卡标识与 HUD 现用英文。

## 第一关设计 · 夜班

1. **探索与攀爬。** 从地面出发，沿亮色防滑条踩工具箱和凳子跳上实验台，再借仪器攀上样品架。值班终端和部分空箱提供线索。
2. **找回晶体。** 在样品架最高处抽取补给，拿到紫色晶体后带回实验台上的紫色底座。
3. **调镜试射。** 四面镜子各有两个朝向，可按 E 转动 90°。在发射器旁按 E，观察分段光束、四格能量仪表和失败提示，再调整镜面重试。
4. **走到出口。** 接收器点亮后，出口指示灯变绿，门向上开启，露出维修走廊。到达门框即通关，位置和视角停在触发时的状态，按 R 可以重玩。

每发从 **4 点**能量开始。每反射一次扣 **1 点**，归零时光束停止。已安装的晶体每发最多补能一次，补 **2 点**，总量上限为 **4 点**。接收器需要至少 **2 点**才会开门。重发免费，保留镜面朝向。

<details>
<summary>第一关解法与验收参考</summary>

从初始状态旋转 1 号和 3 号镜。光路依次经过发射器、1 号镜、2 号镜、晶体、3 号镜、4 号镜和接收器。能量变化为 `4 → 3 → 2 → 4 → 3 → 2`。当前四镜布局有 16 种组合，只有一种能开门。

</details>

## 美术、叙事与声音

- **小机器人视角。** 实验台、凳子和样品架形成高度差。亮色防滑条引导攀爬，紫色留给晶体及底座，门框指示灯标记出口状态。
- **空间实验室夜景。** 四扇有厚度的观察窗通向独立的外景空间，星空和天体在远处，横向移动会看到窗框遮挡和视差。大月亮使用 Fab `moon1` 模型与颜色、法线贴图，配套材质为 `M_ExteriorFabMoon`。靠窗为冷蓝光，实验台保留暖色工作灯。
- **场景陈设。** 工具箱、示波器、样品架、值班铺位和维修走廊组成基础场景。实验室内放有 Fab 植物，显微镜、天平和试剂瓶布置在实验台附近。
- **值班生活区。** 平面图把维修走廊放在上方时，左侧就是 WorkshopCamera 所在的一面墙。整面墙向外推了 1.9 米，实验室仍呈矩形。铺位、Fab 电脑值班桌和储物柜沿新墙分开布置，前方留出连续通道。
- **复古科考站。** 主关卡使用 Cosmic Retro 的舱床、设备柜、墙板和实验仪器。样本舱与双屏分析仪分居观察窗两侧，出口旁有检修终端，生活区保留原来的 Fab 值班电脑。
- **高处随机补给箱。** 对长木箱按 E 抽取，再按 E 领取箱口上方的奖品。首抽在 M1911 和 Ray Gun 中随机，第二抽固定为魔法晶体，之后枪械、晶体和泰迪熊各占四分之一。领取枪械后按鼠标左键开火。
- **电视螃蟹波次。** 每次抽出枪械，角桌上的四台电视各以一秒间隔放出四只螃蟹。第一波每只需要命中两次，后续每波增加一次。螃蟹成功攻击后也会倒下，清完当前一波后玩家回满血。
- **环境叙事。** 维修机器人不说话。可读的 Ada 值班记录交代了断电和晶体去向。概念文档中的旧 AI「余晖」是后续叙事设想。
- **音画反馈。** 箱扣、镜面、发射、反射、晶体充能和开门有合成音效。光束颜色、四格仪表和接收器状态帮助玩家判断能量变化。

## 后续设计设想

核心体验是观察空间、安排路线、计算能量，再用一次试射验证推理。面向喜欢空间解谜的玩家，概念阶段以 Windows PC、键鼠和 Steam 为目标。原计划单间约 3–8 分钟、一章约 40 分钟，节奏仍待试玩验证。参考作品包括《Portal》《The Talos Principle》和《The Turing Test》。公开试玩版、短视频和解谜社区活动属于发布设想。

| 关卡想法 | 新决策 |
| --- | --- |
| 充能岔路 | 两条路线都能抵达接收器。过早充能会浪费 1 点，玩家比较晶体位置，再决定走哪条路。 |
| 继电器舱 | 先给维修接收器供电，打开隔板，再调整光路去开启出口。 |
| 余晖档案室 | 出口需要 2 点，档案终端需要 3 点。玩家可以继续优化光路，解锁一段档案。 |

当前交付范围是第一关。上述后续关卡、章节时长和发行目标均属于设计规划。

## 工程维护与验证

| 文件或目录 | 用途 |
| --- | --- |
| [afterglow_rules.py](Content/Python/afterglow_rules.py) | 镜面方向、光路和能量判定 |
| [workshop_runtime.py](Content/Python/workshop_runtime.py) | 第一人称输入、交互、场景碰撞接入、HUD 和通关 |
| [workshop_motion.py](Content/Python/workshop_motion.py) 与 [lab_layout.py](Content/Python/lab_layout.py) | 角色移动、跳跃、碰撞与关卡基准坐标 |
| [workshop_exterior.py](Content/Python/workshop_exterior.py)、[workshop_moon.py](Content/Python/workshop_moon.py)、[workshop_corridor.py](Content/Python/workshop_corridor.py) | 外景、月面材质、维修走廊的编辑器制作脚本 |
| [workshop_living.py](Content/Python/workshop_living.py) | 主关卡值班生活区和 Fab 电脑的布置脚本 |
| [workshop_scifi.py](Content/Python/workshop_scifi.py) | 主关卡 Cosmic Retro 家具、实验仪器和样本舱的布置脚本 |
| [workshop_random_box.py](Content/Python/workshop_random_box.py) | 高处补给箱的开合动画与抽取状态 |
| [install_workshop_random_box.py](Content/Python/install_workshop_random_box.py) | 主关卡木箱、Fab 奖品、问号与灯光的布置脚本 |
| `Content/StylizedHomePlantsFree`、`Content/FabDressing/Lab`、`Content/Fab/Moon`、`Content/WorkshopAudio` | 植物、独立实验室道具、月球包和机关音效 |

布置新增物件时，从机器人视角检查位置、遮挡和攀爬间距。当前角色使用 Python 自定义碰撞，Fab 素材自带的 UE 碰撞不会自动接入。修改必经路线时，同时检查 `lab_layout.py` 中的碰撞尺寸和 `workshop_runtime.py` 的场景碰撞接入。旧版生成脚本 `build_first_person_lab.py` 用于重建早期夜班地图，日常编辑请打开主关卡资产。

- **光路规则检查。** 在项目目录运行 `python -B check_rules.py`，检查 16 种镜面组合、晶体必要性和重复发射。
- **整关 PIE 检查。** 在 UE 启动参数中传入 `-ExecutePythonScript="D:/UE游戏/Afterglow/Content/Python/validate_workshop.py"`。默认验证主关卡和 Fab 月球，覆盖攀爬、碰撞、布置、光路、开门与通关。需要验证历史地图时，可设置 `AFTERGLOW_VALIDATE_MAP`。
- **试玩画面。** [月亮与实验台](Saved/NightWatchFabMoon.png) · [横移后的窗外视差](Saved/NightWatchFabMoonShift.png) · [通关时的维修走廊](Saved/NightWatchFabMoonCorridor.png)。

原始概念来源为 [2026 年 10 月 26 日概念文档](../概念文档_第17组_刘科阳_8002124173.docx)及其[文字提取](../游戏需求提取.txt)。本 README 汇总现行设计、历史版本和后续设想。

## 打包与发布（里程碑 2）

- **一键打包：** 双击 `package_windows.bat`（或手动调用 `RunUAT.bat BuildCookRun`），输出到 `..\..\AfterglowBuild\Windows`。本机已实测 Shipping 打包与 C++ 模块编译链接成功：`Afterglow.exe` 为引导程序，内容位于 `Afterglow/Content/Paks/Afterglow-Windows.pak`（约 396 MB，整包约 612 MB）。
- **打包配置：** `Config/DefaultGame.ini` 中关闭 IoStore / Zen（`bUseIoStore=False`、`bUseZenStore=False`），规避中文工程路径在 Zen oplog 中的编码问题；`Config/DefaultEngine.ini` 的 `[DevOptions.Shaders]` 限制了着色器编译进程数与内存，避免 16 GB 机器上 ShaderCompileWorker 内存不足。
- **安装程序与免安装包：** `交付/Afterglow_Setup_v1.0.0.exe`（Inno Setup，按当前用户目录安装，创建桌面 / 开始菜单快捷方式与卸载项）与 `交付/Afterglow_Portable_v1.0.0.zip`。
- **独立运行时（C++）：** `Source/Afterglow/Public|Private` 包含 `AfterglowCore`（`AfterglowRules` 光路 / 固定件 / 运动）、`AfterglowNav`（蟹怪网格寻路与波次）、`AfterglowParts`（双武器反馈与弹道、血量 HUD、`WBP_GPTMonologue` 独白、补给箱）、`AfterglowWorkshop`（会话、输入、交互、HUD、通关与 44 项内建自测）以及模块启动代码 `Afterglow.cpp`。Shipping 会剥离 Actor Label，运行时的标签查找由 `Private/AfterglowActorMap.inl`（由编辑器场景导出生成）完成；`Config/DefaultGame.ini` 的 `DirectoriesToAlwaysCook` 保证运行时动态加载的材质、音频、UMG 与尼亚加拉特效被打入 pak。
- **独立版自测：** 安装或解压后运行 `Afterglow.exe -AfterglowSelfTest -windowed -ResX=960 -ResY=540`，结果写入 `%LOCALAPPDATA%\Afterglow\Saved\AfterglowCppSelfTest.txt`（首行 `AFTERGLOW_CPP_VALIDATED 44/44`）。
- **工程维护文件：** [Afterglow.uproject](Afterglow.uproject) 已注册 `Afterglow` 运行时模块与 Python 编辑器插件；`Source/Afterglow/Afterglow.Build.cs` 依赖 Core、CoreUObject、Engine、InputCore、ApplicationCore、Slate、SlateCore、UMG、Niagara。
