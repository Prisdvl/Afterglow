# 变更日志（CHANGELOG）

本项目遵循「里程碑」版本线；版本号 `v1.0.0` 对应里程碑 2 最终成品（截止 2027-01-01，冲刺自 2026-12-11 开始）。

## [v1.1.1] — 2026-12-17

- 增加低温样本库和主控信号塔。双接收器记录两次试射的结果，终章加入第二颗晶体、六面镜和强度更高的蟹潮。
- 三关读取各自的光路、门、电视刷新点、出生点和独白配置。新增主菜单、Esc 暂停、关卡选择与结算，保存解锁进度、最佳用时和 S/A/B 评级。
- Windows Shipping 同时分发应用本地 VC++ 运行库与中文字体。补充 30 发标准解、单点接收、重复过晶体和五组补给箱首抽、次抽回归。

## [v1.0.0] — 2026-12-16 修订：视觉设计规范与里程碑 2 文档表述正式化

### 变更

- **视觉设计规范（16 页）**：逐页将口语化、拟人化与宣传式表述改为书面说明语言，包括核心主题、氛围参考、音效参考、实景参考、透视、色彩、线条与材质、动画、附加视觉元素、概念设计、界面设计、文件格式规范与参考来源各页；版式与页数不变（16 页）。
- **里程碑 2 文档（12 页）**：按课程期末交付文档的书面语体重写“简短描述”“里程碑定位”“交付物”“范围说明”“验收标准”“风险评估”“分工”与“里程碑指南对照”各节，补充“期末最终交付文档”标识；删除防御性、口语化表述，保留实际交付状态、未完成项与未执行测试的如实标注；章节、表格与页数不变（12 页）。

### 验证

- 视觉设计规范：16 页 PPTX 经 `slidep` 重建并渲染抽检第 2、8、15 页，无溢出或缺字。
- 里程碑 2 文档：Word 重新分页统计 12 页，导出 PDF 逐页核查版式。
- 本次仅修订文档表述，未改动游戏构建、安装包、压缩包与 SHA-256。

## [v1.0.0] — 2026-12-16 补丁：C++ 独立运行时（安装包独立可玩）

### 新增

- **C++ 玩法运行时（刘科阳）**：新增 UE C++ 模块 `Source/Afterglow`，把 `Content/Python` 的全部运行逻辑迁入引擎代码：
  - `AfterglowCore`：光路 / 能量规则、91 个固定件碰撞体、角色运动（移动、跳跃、泵台弹射、土狼时间与跳跃缓冲）；
  - `AfterglowNav`：蟹怪网格寻路、路线平滑与四台电视分批放怪 / 波次清空回血；
  - `AfterglowParts`：M1911 与 Ray Gun 弹道、枪口特效与音效、血量 HUD、`WBP_GPTMonologue` 独白字幕、随机补给箱与奖品展示；
  - `AfterglowWorkshop`：会话、输入、交互、镜面旋转、光束分段与能量仪表、HUD、开门通关，以及 `-AfterglowSelfTest` 内建 44 项自测；
  - `Afterglow.cpp`：模块 ticker 在游戏世界就绪后创建 `AAfterglowWorkshop`；编辑器 PIE 仍保留 Python 校验链路，Shipping 包直接运行 C++ 运行时。
- **Shipping 对象表**：`AfterglowActorMap.inl` 由编辑器场景导出生成（标签 → 对象名），解决 Shipping 剥离 Actor Label 后无法按标签查找对象的问题。
- **打包资源清单**：`Config/DefaultGame.ini` 的 `DirectoriesToAlwaysCook` 纳入 `/Game/Materials`、`/Game/WorkshopAudio`、`/Game/UI`、`/Game/NW_MuzzleFX/Particle_FX`、`/Game/NW_MuzzleFX/Sound/Sfx`、`/Engine/EngineMaterials`，保证运行时动态加载的独白界面、材质与音效均打入 pak。
- **发布产物重制**：安装程序 `Afterglow_Setup_v1.0.0.exe`（427.3 MB）、免安装 zip `Afterglow_Portable_v1.0.0.zip`（453.2 MB）、免安装目录约 612 MB、新 SHA-256 清单，以及更新后的交付说明与下载页。

### 变更

- `package_windows.bat` 改为 `-build` 编译 C++ 模块（移除 `-nocompile`），保留 `-nocompileeditor`。
- 交付说明、下载页与发布说明移除「打包版不含玩法逻辑、需在 UE 编辑器 PIE 中游玩」的限制说明，改为独立版完整玩法说明与验证记录。

### 验证

- 安装后的 `Afterglow.exe -AfterglowSelfTest`：`AFTERGLOW_CPP_VALIDATED 44/44`。
- 安装版实机启动渲染正常，HUD 显示「FIND THE MISSING CRYSTAL」、血量条与提示栏；静默安装 24 个文件 / 616.0 MB，静默卸载后目录清除。

### 已知限制

- 里程碑文档中的第 2 关「低温样本库」、第 3 关「主控信号塔」与 7 个 UMG 界面为冲刺期规划内容，当前工程实装为第 1 关「夜班实验室」（完整可通关）。
- 外部玩家测试与 90 次连续发射回归为 2027-01-01 前验收项，本快照未执行。

## [v1.0.0] — 2026-12-15 里程碑 2 交付快照

### 新增

- **玩法与运行时（彭超）**：第一人称 22 cm 眼高移动 / 跳跃与自定义 AABB 碰撞；M1911 与 Ray Gun 双武器弹道；四台电视分批放出蟹群、按波增加所需命中并清波回血；四面镜能量轨迹 4→3→2→4→3→2 光路结算、晶体每发首次 +2、接收器 ≥2 开门、维修走廊通关。
- **场景与美术（彭真昕）**：`AfterglowNightWatchExterior` 主关卡；四窗墙与 `NightExteriorSky` 星空 / 月亮 / 行星 / 天线外景；`M_Workshop_*` 程序化 Noise 材质；半透明玻璃材质 `M_Workshop_lens_amber`、`M_Workshop_lens_mint`、`M_Workshop_mirror`、`M_Workshop_vial`（Translucent + Fresnel 驱动不透明度），用于发射器 / 接收器透镜、镜面与样本瓶；移除遮挡夜景的窗玻璃。
- **交互与界面（刘昊阳）**：随机补给箱（首次 M1911/Ray Gun、第二次 Crystal、之后 Teddy/Crystal/M1911/Ray Gun 等概率）；`WBP_GPTMonologue` 独白字幕（7 条，4.5–5.5 s，0.32 s 淡出）；PIE 交互校验脚本。
- **文档与验收（鲁瑜）**：`视觉设计规范_第17组_刘科阳_8002124173.pptx`（16 页，含透明透镜实机图与文件格式规范）；`里程碑_2_第17组_刘科阳_8002124173.docx`（12 页，按 v1.0.0 实际交付重写：单关完整版 + C++ 独立运行时、12 项交付物、未纳入范围如实列明、90/80/60 评分口径与 T1–T8 必测、R1–R9 风险、成员分工）；`validate_workshop.py` 120 项检查点。
- **系统与发布（刘科阳）**：仓库初始化与分支规范；`Config/DefaultGame.ini` 项目信息与打包设置；Windows x64 Shipping 打包（`package_windows.bat`）；Inno Setup 安装程序与免安装 zip；发布页与 SHA-256 校验清单。

### 变更

- 里程碑文档的冲刺周期、检查点、熔断点、风险日期由 12/16–01/05 修正为 **2026-12-11 至 2027-01-01**（C1 12/17、C2 12/24、C3 12/29 冻结、C4 12/30 RC、12/31 缓冲、01-01 答辩交付），基本信息表增加「开始日期」。
- 打包配置关闭 IoStore / Zen，规避中文路径在 Zen oplog 中的编码错误；限制着色器编译 workers 以避免 OOM。

[v1.0.0]: https://example.invalid/afterglow/releases/tag/v1.0.0
