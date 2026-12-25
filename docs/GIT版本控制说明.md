# Git 版本控制说明（第 17 组 · 余光计划小组）

本仓库为《余光计划：最后一束光》（PROJECT AFTERGLOW）的完整课程交付仓库，覆盖 UE 工程、玩法与美术脚本、三份课程文档以及发布说明。仓库采用「`main` 保护 + 每位组员一条 `feature/*` 分支 + 负责人 `--no-ff` 合并」的简化 Git Flow，保证每一条提交都能追溯到具体成员与可验收的交付物。

## 1. 成员与分支对照

| 成员 | 角色 | 分支 | 负责范围 |
| --- | --- | --- | --- |
| 刘科阳 | 负责人 / 系统与发布 | `main`、`feature/release-v1.0`、`feature/cpp-runtime` | 工程配置、光路规则、合成音频、C++ 独立运行时、打包与发布、合并与打标签 |
| 彭超 | 玩法程序 | `feature/combat-waves` | 第一人称运行时、自定义碰撞、双武器弹道、电视蟹潮 |
| 彭真昕 | 关卡与美术 | `feature/scene-art` | 月下实验室关卡、四窗夜景、程序化材质与透明镜片、陈设 |
| 刘昊阳 | 交互与 UI | `feature/ui-interaction` | 随机补给箱、独白字幕与 Slate 界面、交互校验 |
| 鲁瑜 | QA / 文档 | `feature/qa-docs` | 视觉设计规范 PPT、里程碑 2 文档、120 项关卡校验 |

分支拓扑（`git log --graph --oneline --all`）：

```text
*   merge: 合入 feature/cpp-runtime（刘科阳：C++ 独立运行时与独立可玩安装包）
|\
| * feat(runtime): C++ 玩法运行时、独立版打包与 44 项内建自测
|/
*   merge: 合入 feature/qa-docs（鲁瑜）
|\
| * docs(qa): 视觉设计规范 16 页 PPT、里程碑 2 文档与 120 项关卡校验
|/
*   merge: 合入 feature/ui-interaction（刘昊阳）
|\
| * feat(ui): 随机补给箱交互、独白字幕界面与 PIE 战斗校验
|/
*   merge: 合入 feature/scene-art（彭真昕）
|\
| * feat(art): 月下实验室关卡、程序化材质与透明镜片
|/
*   merge: 合入 feature/combat-waves（彭超）
|\
| * feat(combat): 第一人称光路运行时、双武器射击与电视蟹潮
|/
* chore(project): 初始化仓库——工程配置、核心规则与合成音频基础
```

## 2. 提交规范

格式：`<type>(<scope>): <摘要>`，一行不超过 72 个字符，正文用 `-` 列要点。类型与 scope 约定：

| type | 用途 | 示例 |
| --- | --- | --- |
| `feat` | 新功能 / 新内容 | `feat(combat): 第一人称光路运行时、双武器射击与电视蟹潮` |
| `docs` | 文档与交付物 | `docs(qa): 视觉设计规范 16 页 PPT、里程碑 2 文档与 120 项关卡校验` |
| `merge` | 负责人把成员分支合入 `main` | `merge: 合入 feature/combat-waves（彭超：…）` |
| `fix` / `chore` / `art` | 修复 / 杂项 / 美术调整 | — |

每次提交前先在本地确认「工程能在 UE 中打开、`python -B check_rules.py` 与 `validate_workshop.py` 通过」，提交信息中的 scope 与上表成员分工一致。提交者与作者使用本人学号邮箱（`<学号>@stu.edu.cn`），避免共用账号导致无法区分贡献。

## 3. 分支与合并规则

1. `main` 只接受合并与负责人的发布提交，任何时候 `main` 都能打开工程并进入 `AfterglowNightWatchExterior`。
2. 每位组员从当时的 `main` 切出自己的 `feature/<任务>` 分支，只提交自己负责的文件集合（见第 1 节）；互不重叠的目录避免冲突。
3. 成员分支完成后由负责人在本地合并（`git merge --no-ff`），保留成员提交与合并记录；出现冲突由对应成员与负责人共同解决。
4. 发布提交在 `feature/release-v1.0` 上完成（发布说明、CHANGELOG、文档更新），合入 `main` 后打附注标签 `v1.0.0`。
5. 回滚：某成员功能异常时回退对应合并提交（`git revert -m 1 <merge>`），不删除历史。

## 4. 标签与发布

| 标签 | 内容 | 对应里程碑 |
| --- | --- | --- |
| `v1.0.0` | 最终成品：第 1 关「夜班实验室」完整可通关（C++ 独立运行时，安装包独立可玩）、透明镜片、16 页视觉规范、里程碑 2 文档、打包与安装交付；第 2、3 关与 7 个 UMG 界面为冲刺期规划 | 里程碑 2（2027-01-01 截止） |

## 5. 仓库内容与忽略策略

入库内容：

- `UE游戏/Afterglow/`：`Source/`（C++ 独立运行时模块与 `AfterglowActorMap.inl`）、`Config/`（工程与打包配置）、`Content/`（Maps、Materials、脚本 `Python/`、素材包）、`README.md`、`check_rules.py` 等；
- `视觉设计规范_第17组_刘科阳/`：最终 PPT、`slides/` 源文件、`assets/` 实机截图与参考素材；
- `里程碑_2_第17组_刘科阳.docx`：最终里程碑文档；`_work/build_milestone2_final.py` 为 v1.0.0 实际交付版生成脚本（`_work/build_milestone2_html.py` 为早期计划版）；
- `docs/`：本说明、发布说明与交付清单；根目录 `CHANGELOG.md`。

不入库（由 `.gitignore` 排除，可由工程重建或体积过大）：

- `UE游戏/Afterglow/DerivedDataCache/`、`Intermediate/`、`Binaries/`、`Build/`、`Saved/`（含 Cooked、StagedBuilds、日志与自动保存）、`*.log`；
- `_work/`（除文档生成脚本）、`.slidep/`、`.cache/`、`.workbuddy/`、`__pycache__/`；
- `交付/`：打包产物、安装程序、zip 包等发布二进制，通过下载页与 SHA-256 清单单独交付，避免仓库膨胀。

## 6. 常用命令与检查

```bash
git switch main && git pull --ff-only            # 同步基线
git switch -c feature/<任务> main                 # 从最新 main 开分支
git add <自己负责的文件> && git commit -m "feat(<scope>): <摘要>"
git switch main && git merge --no-ff feature/<任务>   # 负责人合并并写 merge 说明
git tag -a v1.0.0 -m "里程碑 2 最终成品"           # 发布打标签
git log --graph --oneline --all --decorate        # 查看分支拓扑
git shortlog -sne                                 # 查看成员提交统计
```

发布前检查清单：`main` 工作区干净、标签已推送、`README.md` 的运行与操作说明与当前版本一致、`validate_workshop.py` 输出 `AFTERGLOW_WORKSHOP_VALIDATED 120 checkpoints`、`check_rules.py` 无报错。


## 7. 里程碑 2 的后续版本

三关版本在 `feature/release-v1.1` 交付，由负责人合入 `main`，并在合并提交上建立附注标签 `v1.1.1`。沿用既有成员分支与作者记录。课程文档记录 v1.0.0 的交付快照，后续构建的测试证据见《[v1.1.1 验收记录](验收记录_v1.1.1.md)》。

[小组仓库](https://github.com/Prisdvl/Afterglow) · [v1.1.1 发布附件](https://github.com/Prisdvl/Afterglow/releases/tag/v1.1.1)

## 8. 历史版本 v1.2.0

在 `feature/playtest-atmosphere` 完成三关玩法、界面、地图和晶体交互回归。Windows Shipping 构建及免安装包异目录测试通过后合入 `main`，标记 `v1.2.0`。安装包与 ZIP 通过 GitHub Release 分发，仓库保留源码、地图、校验值和[测试记录](验收记录_v1.2.0.md)。

## 9. 双光路版

v1.4.1 保留原发布记录。12 月 25 日确认的双光路最终版单独标记为 v1.4.1-dual。主分支包含对应的 C++ 程序、操作指南、验收记录和公开课程文档，gh-pages 分支维护下载页。安装程序、免安装 ZIP 与 SHA256SUMS.txt 一同随 GitHub Release 提供。
