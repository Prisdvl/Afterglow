# 《余光计划：最后一束光》 v1.4.1

第 17 组 · 项目负责人刘科阳 · Windows x64

## 启动

从 [双光路最终版](https://github.com/Prisdvl/Afterglow/releases/tag/v1.4.1-dual) 下载安装程序，或完整解压 Afterglow_Portable_v1.4.1.zip 后运行根目录的 Afterglow.exe。保留同级的 Engine 和 Afterglow 文件夹。双光路版的标签为 v1.4.1-dual，游戏内版本号为 v1.4.1。

## 操作

| 操作 | 按键 |
| --- | --- |
| 移动、转向、跳跃 | WASD、鼠标、空格 |
| 开箱、拾取、装槽、转镜、切换偏振、操作终端 | 靠近并瞄准目标，按 E |
| 射击、换弹、使用护甲电池 | 鼠标左键、R、4 |
| 抓取场景表面、松开钩爪 | Q、再次按 Q |
| 滑铲 | 向前加速至足够速度后按左 Ctrl |
| 分级提示、镜面复位 | H、Ctrl+H |
| 暂停、重玩、灵敏度 | Esc |

## 三关路线

1. **夜班工坊**。开箱取得武器和晶体，装槽后调整镜面。点亮接收器后，沿维修走廊前进。
2. **低温样本库**。绕过冷冻舱，击败精英并回收晶体。依次点亮两座接收器，再操作出口控制台。
3. **主控信号塔**。回收两颗晶体并完成双光路，解除隔离。巨蟹锁定切割方向后横移或寻找掩体，半血后留意追加弹幕。击败巨蟹后到检修镜前交互。

<details>
<summary>解谜提示（含偏振规则）</summary>

冷库和信号塔都要点亮 A、B 两座接收器，顺序不限。瞄准偏振片按 E，在青色 A 档直通和琥珀色 B 档分流之间切换。看接收器顶盖上的字母，把光送到同档接收器。每座接收器需要至少两点能量，点亮后会保持。Ctrl+H 只复位镜子。

黑色顶盖上带斜线的是固定棱镜，能让光束转弯，不消耗能量。带叉的是吸收器，光到这里就会停止。瞄准能转动的镜片时，提示会列出它带动的其他镜片。

- 冷库的两条路共用一颗晶体。换档后，光会从另一侧照到 3 号镜。先把光引进晶体，再检查最后一次反射。
- 信号塔的两条路各用一颗晶体。1 和 3、2 和 6 分别成对转动。调节 2 或 6 还会带动 4，调节 4 会带动 5。若光束在偏振片之前就中断，先检查入口的 4 和 5。

</details>

## 自动检查

在解压目录打开 PowerShell，逐条运行，等待上一条结束。使用独立测试目录，避免影响正常存档。

```powershell
.\Afterglow.exe -AfterglowSelfTest "-UserDir=$env:TEMP\AfterglowQA1"
.\Afterglow.exe -AfterglowTestMap=/Game/Maps/AfterglowLevel2 -AfterglowSelfTest "-UserDir=$env:TEMP\AfterglowQA2"
.\Afterglow.exe -AfterglowTestMap=/Game/Maps/AfterglowLevel3 -AfterglowSelfTest "-UserDir=$env:TEMP\AfterglowQA3"
.\Afterglow.exe -AfterglowTravelTest "-UserDir=$env:TEMP\AfterglowQATravel"
```

各测试目录的 Saved 子目录保存报告。第二、三关默认先测 B 后测 A。追加 `-AfterglowAFirst` 并换用独立测试目录，可复测另一种顺序。两组测试均会检查单一档位能否绕过另一条光路、联动镜是否影响偏振片，以及晶体和接收器的判定。

## 从源码构建

使用 UE 5.8、Visual Studio 2022 C++ 工具链和项目的 Development Editor 模块。将工程解压至英文短路径，先生成工程文件并编译 AfterglowEditor（Development Editor / Win64），按实际位置设置 UE_ROOT，运行 package_windows.bat。默认输出到工程上两级的 AfterglowBuild/Windows。烘焙需要项目编辑器模块，清理缓存时请保留 Binaries/Win64 中的编辑器文件。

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
