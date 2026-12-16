# -*- coding: utf-8 -*-
"""Build the final milestone-2 document matching the actual shipped v1.0.0 build."""
import html as H
import re
from pathlib import Path

from tencent_docx import Document
from tencent_docx.shared import Pt, RGBColor, Cm
from tencent_docx.enum.text import WD_ALIGN_PARAGRAPH as AL

CN = 'Microsoft YaHei'
DARK = '14272F'
TEAL = '178C8C'
MUTED = '5C7276'
AMBER = '8A5A2E'
BODY = '2C3E43'


def esc(s):
    return H.escape(str(s), quote=False).replace('\n', '<br/>')


def tbl(headers, rows, widths, caption=None, info=False, center_cols=(), first_bold=True, table_class=None):
    assert abs(sum(widths) - 17.0) < 0.01, (caption, sum(widths))
    out = []
    if caption:
        out.append(f'<p class="cap">{esc(caption)}</p>')
    tot = sum(widths)
    cols = ''.join(f'<col style="width:{w / tot * 100:.2f}%"/>' for w in widths)
    ths = []
    for j, h in enumerate(headers):
        align = 'center' if j in center_cols else 'left'
        ths.append(f'<th style="text-align:{align}">{esc(h)}</th>')
    trs = [f'<table class="{table_class or ("info" if info else "data")}"><colgroup>{cols}</colgroup><tr>{"".join(ths)}</tr>']
    for i, row in enumerate(rows):
        tds = []
        for j, val in enumerate(row):
            styles = []
            if i % 2 == 1:
                styles.append('background-color:#F0F5F4')
            if j in center_cols:
                styles.append('text-align:center')
            cls = ' class="b"' if (first_bold and j == 0) else ''
            st = f' style="{";".join(styles)}"' if styles else ''
            tds.append(f'<td{cls}{st}>{esc(val)}</td>')
        trs.append('<tr>' + ''.join(tds) + '</tr>')
    trs.append('</table>')
    out.append(''.join(trs))
    return ''.join(out)


CSS = """
body { font-family: 'Microsoft YaHei'; font-size: 10.2pt; color: #2C3E43; line-height: 1.5; }
p { font-family: 'Microsoft YaHei'; font-size: 10.2pt; color: #2C3E43; margin-top: 0px; margin-bottom: 5pt; line-height: 1.5; text-align: justify; }
h1 { font-family: 'Microsoft YaHei'; font-size: 14pt; color: #14272F; font-weight: bold; margin-top: 12pt; margin-bottom: 4pt; }
h2 { font-family: 'Microsoft YaHei'; font-size: 11.2pt; color: #178C8C; font-weight: bold; margin-top: 8pt; margin-bottom: 3pt; }
p.cap { font-family: 'Microsoft YaHei'; font-size: 8.6pt; font-weight: bold; color: #178C8C; margin-top: 7pt; margin-bottom: 2pt; text-align: left; }
p.note { font-family: 'Microsoft YaHei'; font-size: 8.6pt; color: #5C7276; margin-top: 2pt; margin-bottom: 6pt; line-height: 1.35; text-align: left; }
table { border-collapse: collapse; width: 17cm; margin-bottom: 4pt; }
th { background-color: #14272F; color: #FFFFFF; font-family: 'Microsoft YaHei'; font-size: 8.4pt; font-weight: bold; padding: 3px 5px; border: 1px solid #A9BCBA; line-height: 1.2; vertical-align: middle; }
td { font-family: 'Microsoft YaHei'; font-size: 8.3pt; color: #2C3E43; padding: 3px 5px; border: 1px solid #B9C8C6; line-height: 1.28; vertical-align: top; }
td.b { font-weight: bold; color: #1F2C30; }
table.info td { font-size: 9pt; }
table.info th { font-size: 8.8pt; }
table.compact td { font-size: 7.9pt; line-height: 1.22; padding: 2px 4px; }
table.compact th { font-size: 8pt; padding: 2px 4px; }
"""

parts = []
add = parts.append


def p(text, cls=None, style=None, size=None, bold=False, color=None, align=None):
    cls_attr = f' class="{cls}"' if cls else ''
    styles = []
    if style:
        styles.append(style)
    if size:
        styles.append(f'font-size:{size}pt')
    if bold:
        styles.append('font-weight:bold')
    if color:
        styles.append(f'color:#{color}')
    if align:
        styles.append(f'text-align:{align}')
    st = f' style="{";".join(styles)}"' if styles else ''
    add(f'<p{cls_attr}{st}>{text}</p>')


# ------------------------------------------------------------------ title
add('<p style="text-align:center;font-size:9.5pt;font-weight:bold;color:#178C8C;letter-spacing:2px;margin-top:2pt;margin-bottom:2pt;">MILESTONE 2　/　FINAL RELEASE</p>')
add('<p style="text-align:center;font-size:25pt;font-weight:bold;color:#14272F;margin-top:0pt;margin-bottom:2pt;">里程碑 2：最终成品</p>')
add('<p style="text-align:center;font-size:11.2pt;font-weight:bold;color:#178C8C;margin-bottom:2pt;">《余光计划：最后一束光》　PROJECT AFTERGLOW｜3D 第一人称光路解谜</p>')
add('<p style="text-align:center;font-size:9.8pt;color:#5C7276;margin-bottom:8pt;">Unreal Engine 程序设计课程　·　第 17 组（余光计划小组）　·　期末最终交付文档</p>')

info_rows = [
    ('文档名称', '里程碑 2 文档 —— 最终成品（Final Release）'),
    ('课程 / 小组', 'Unreal Engine 程序设计　·　第 17 组（余光计划小组）'),
    ('项目名称', '《余光计划：最后一束光》（PROJECT AFTERGLOW）'),
    ('项目负责人', '刘科阳（学号 8002124173）'),
    ('团队成员', '刘科阳、彭超、彭真昕、刘昊阳、鲁瑜'),
    ('开始日期', '2026 年 12 月 11 日（第 13 周，3 周冲刺起点）'),
    ('制作日期', '2026 年 12 月 16 日（按 v1.0.0 实际构建撰写）'),
    ('截止日期', '2027 年 1 月 1 日（元旦 · 第 16 周课堂展示并交付）'),
    ('答辩人', '刘科阳、彭真昕、鲁瑜（3 人）'),
    ('文档版本', 'v1.0 最终交付版（以随附安装包 Afterglow_Setup_v1.0.0.exe 为准）'),
]
add(tbl(['项目', '内容'], info_rows, [3.0, 14.0], caption='表 1　里程碑基本信息', info=True))

add('<h1>简短描述</h1>')
p('本次里程碑历时三周（2026-12-11 至 2027-01-01，第 16 周课堂），目标是将《余光计划：最后一束光》从编辑器内的原型推进为可安装、可独立通关的最终成品。截至制作日，v1.0.0 已完成：玩法整体由编辑器 Python 迁移至工程 C++ 模块 <b>Source/Afterglow</b>（约 4,100 行运行时逻辑与 475 行 Actor 映射表），以 Windows x64 Shipping 配置打包，并制作 Inno Setup 安装程序（427.3 MB）与免安装压缩包（453.2 MB）。安装后的 <b>Afterglow.exe</b> 不依赖 UE 编辑器或 Python，启动后直接进入「夜班实验室」，可完成完整流程：探索与攀爬 → 打开补给箱 → 清除蟹潮并取得晶体 → 装入插槽 → 旋转四面镜 → 试射 → 能量按 4→3→2→4→3→2 结算 → 接收器点亮开门 → 进入维修走廊并触发结局独白。')
p('根据实际进度，最终交付范围确定为“单关完整打磨、C++ 独立运行时与安装发布”。夜班实验室包含完整的解谜—补给—战斗—叙事流程、常驻 HUD、7 条独白字幕、6 条合成交互音效，以及透明镜片、镜面与样本瓶等材质升级。原规划的第 2、3 关与 7 个 UMG 界面未纳入 v1.0.0，已在 2.3 节列明，不计入本次验收。下文“已执行”结论均来自实际构建或安装包测试；外部测试与性能实测尚未执行，未填写相关数据。')

# ------------------------------------------------------------------ 1
add('<h1>一、里程碑定位：由编辑器原型到独立可分发成品</h1>')
p('里程碑 1（2026-11-27）交付的是编辑器 PIE 环境下的第 1 关可玩原型：光路规则、转镜、发射、反射与充能、接收、开门及走廊判定均已成立，但玩法逻辑由 <b>Content/Python</b> 驱动。由于打包版本不包含编辑器 Python 模块，原型离开开发机后无法交互运行。里程碑 2 的核心任务因此不是继续扩充内容，而是将该原型转化为可在普通 Windows 计算机上安装并运行的独立成品，并在此基础上完成单关内容打磨。')
p('冲刺初期计划扩展为 3 个关卡并补齐 7 个 UMG 界面。项目组在 12 月中旬评估后调整范围：其一，22 天内同时完成两关新内容、全套菜单、C++ 迁移、打包与测试，投入不足将导致各模块均难以达到交付质量；其二，玩法若继续依赖编辑器 Python，新增关卡与界面无法随安装包分发。基于此，资源集中到“C++ 独立运行时、单关完整度、安装与发布”，未完成部分在 2.3 节列为缺口。')
add(tbl(
    ['里程碑', '周次 / 截止日期', '核心目标', '交付状态'],
    [
        ('里程碑 1\n游戏原型', '第 9–11 周\n2026-11-27', '第一关在 UE 编辑器 PIE 内可通关：移动、转镜、试射、能量结算、晶体充能、接收器开门与走廊判定；玩法逻辑为 Content/Python。', '已交付（编辑器 PIE 内）'),
        ('里程碑 2\n最终成品（本次）', '第 13–16 周\n2026-12-11 至\n2027-01-01', '把第一关完整玩法迁入 C++；打磨材质、HUD、字幕与音效；交付 Windows Shipping、安装程序、免安装 zip、下载页；第 2–3 周完成外部测试与 RC。', 'v1.0.0 构建已交付\n2026-12-16\n（外部验收按计划推进）'),
    ],
    [2.0, 2.6, 9.6, 2.8], caption='表 2　学期里程碑路线图（本次为最后一次交付）', center_cols=(3,)))

# ------------------------------------------------------------------ 2
add('<h1>二、交付物</h1>')
add('<h2>2.1 最终成品 v1.0.0：已实装的内容</h2>')
p('最终交付物为安装后可直接游玩的单关完整版本，而非仅可在开发环境运行的工程文件。关卡「夜班实验室」围绕一条 8–15 分钟的核心体验流程组织：玩家以 22 cm 眼高的第一人称视角探索实验室，从补给箱取得武器以应对自电视中出现的蟹怪，取得 115 号晶体并装回插槽，再通过旋转四面镜将光束以正确的能量送达接收器，开启维修门。全部规则共用同一套实现，不包含针对特定情况的脚本分支。')
add('<!--PAGEBREAK-->')
add(tbl(
    ['模块', '已实装内容', '可观察的验收点'],
    [
        ('关卡与移动',
         '「夜班实验室」（AfterglowNightWatchExterior）完整 3D 场景；第一人称固定 22 cm 眼高、91° 水平 FOV、1 cm 近裁剪；WASD 移动 + 鼠标视角，重力 / 跳跃 / 土狼时间 / 跳跃缓冲、家具与箱体碰撞、泵台弹射。',
         '能在桌面、箱顶、货架、机箱与地面间移动跳跃；不能穿墙或穿过关闭的门；月窗、家具、灯具与透明镜片全部正常渲染。'),
        ('光路核心',
         '四面可旋转镜（朝向 0/1，交互一次翻转 90°）、发射器、晶体插槽、接收器、分段光束与四格能量仪表。规则：每次发射起始 4 点能量；每反射一次 −1；每颗晶体每发首次经过 +2、上限 4；同一发内同一晶体只生效一次；接收器 ≥2 点才点亮开门。',
         '未装晶体或初始镜向试射不成功；装入晶体并把四面镜调到 [0,0,1,1] 后，轨迹为 4→3→2→4→3→2，接收器以 2/4 点亮，维修门升起、线缆灯逐盏变亮。'),
        ('补给箱',
         '问号补给箱 SampleBox：盖子 0.35 s 抬起到 78°、转轮 1.65 s 减速、0.32 s 合盖；首轮随机给出 M1911 或 Ray Gun，第二轮必出 115 晶体，此后在泰迪熊 / 晶体 / 武器间随机；奖品悬停到 191 cm 展示，E 拾取或装备。',
         '箱体可反复开启抽奖；抽到武器时触发一轮蟹潮；拿到晶体后 HUD 改为提醒送回插槽；泰迪熊可检视但不可装备。'),
        ('战斗与生存',
         '四台电视 CrabTV1–4 每轮分 4 批共放出 16 只蟹怪（对象池 16）；蟹怪在不规则家具间网格寻路、跳跃、绕障并近身攻击；M1911 单发直射，Ray Gun 范围伤害；玩家 100 HP，被击中 −20，清空当轮蟹潮回满，归零提示按 R 重来。',
         '一轮蟹潮完整生成并可清空；血量条实时变化；受击 / 命中 / 枪口闪光与音效可见可听；生命归零显示 ROBOT DISABLED / R RESTART，按 R 回到初始状态。'),
        ('HUD 与叙事',
         '常驻 HUD 包含中心准星、目标行、E 交互提示、提示栏、生命条与 PULSE 能量读数；WBP_GPTMonologue 独白字幕 7 条（4.5–5.5 s，0.32 s 过渡），在开局、读值班记录、开箱、蟹潮、取晶、装槽、结局触发。',
         '目标文本随进度切换（FIND THE MISSING CRYSTAL → CARRYING CRYSTAL → CRYSTAL ONLINE → EXIT OPEN → LAB 01 COMPLETE）；E 提示随准星目标变化；中文字幕完整、无缺字、不遮挡准星与血量。'),
        ('视听与材质',
         '冷底暖光的月下轨道实验室；程序化材质与透明镜片 / 镜面 / 样本瓶；6 条合成交互音效（Bounce / Crystal / Door / Latch / Mirror / Pulse）；武器枪口粒子、弹道与命中反馈；月窗与星空外景。',
         '开箱、转镜、装槽、试射、开门、命中均有声画反馈；场景无 DefaultMaterial / WorldGridMaterial；Shipping 包中材质、字幕、音频与特效均正常加载。'),
    ],
    [2.0, 8.0, 7.0], caption='表 3　最终成品 v1.0.0 功能矩阵'))

add('<h2>2.2 交付物清单</h2>')
add('<p>D1–D8 为构成最终成品不可缺少的必需项，均可直接对照安装后的可执行程序核对；D9–D12 为完成交付所需的安装分发、验证与文档。</p>')
add(tbl(
    ['编号', '交付物', '内容与可验收形态', '负责人', '状态'],
    [
        ('D1', 'C++ 独立运行时', 'Source/Afterglow：AfterglowCore（光路 / 运动）、AfterglowNav（蟹怪寻路与波次）、AfterglowParts（战斗 / HUD / 独白 / 补给箱 / 弹道）、AfterglowWorkshop（会话 / 输入 / 交互 / 通关）与 Actor 名映射表；含 44 项内建自测与启动流程。', '刘科阳', '已完成'),
        ('D2', '第 1 关「夜班实验室」完整版', '整关可从头到尾通关；移动、跳跃、泵台、碰撞、补给箱、光路、开门、走廊结局、独白全部可用；无阻断性穿模。', '彭超、刘昊阳', '已完成'),
        ('D3', '美术与材质', '月下实验室场景；冷暖灯光分区；透明镜片、镜面、样本瓶与 HUD 底板材质；无默认材质回退。', '彭真昕', '已完成'),
        ('D4', '补给箱与双武器', 'SampleBox 开合与转轮动画、奖品展示、首轮武器 / 次轮晶体 / 后续随机；M1911 与 Ray Gun 的手持姿态、后坐力、弹道、范围伤害与反馈。', '彭超', '已完成'),
        ('D5', '蟹潮与导航', '4 台电视分批放出 16 只蟹怪；网格寻路、跳跃、绕障、侧移与攻击；对象池 16；清波回满血与归零重来。', '彭超', '已完成'),
        ('D6', 'HUD、独白与提示', '准星 / 目标 / 能量 / 血量 / 交互提示 / 提示栏；WBP_GPTMonologue 7 条字幕；H 键三档提示与 ShiftLog 值班记录。', '刘昊阳、鲁瑜', '已完成'),
        ('D7', '音效与特效', '6 条合成交互音效（Bounce / Crystal / Door / Latch / Mirror / Pulse）；武器枪口粒子、命中特效与战斗音效。', '刘科阳', '已完成'),
        ('D8', 'Windows Shipping 构建', 'Afterglow-Win64-Shipping.exe 158.3 MB；pak 395.5 MB；整个免安装目录 24 个文件、约 612 MB；不加载编辑器 Python。', '刘科阳', '已完成'),
        ('D9', 'Windows 安装程序', 'Inno Setup 简体中文向导，427.3 MB；按当前用户安装到 %LOCALAPPDATA%\\Programs\\Afterglow，无需管理员权限；创建桌面 / 开始菜单快捷方式与卸载项。静默安装 24 个文件、616.0 MB；静默卸载后目录清空。', '刘科阳', '已完成'),
        ('D10', '免安装 zip 与下载页', 'Afterglow_Portable_v1.0.0.zip 453.2 MB；交付目录内静态下载页（安装包 / zip 入口、配置要求、安装步骤、SHA-256）；页面为本地文件，未部署公网托管。', '鲁瑜、刘科阳', '已完成（本地）'),
        ('D11', '验证与自测证据', '安装版 -AfterglowSelfTest 输出 AFTERGLOW_CPP_VALIDATED 44/44；编辑器内 validate_workshop.py 120 个检查点、check_rules.py 通过；安装 / 启动 / 卸载记录。外部测试与 20 分钟性能实测待第 2 周执行。', '刘科阳、鲁瑜', '已完成构建验证\n外部测试待执行'),
        ('D12', '文档与版本库', '本里程碑文档；16 页《视觉设计规范》；README、发布说明、CHANGELOG、SHA256SUMS；Git main 含 C++ 运行时提交与附注标签 v1.0.0，工作区干净。', '鲁瑜、刘科阳', '已完成'),
    ],
    [0.85, 2.4, 8.85, 2.25, 2.65], caption='表 4　里程碑 2 交付物清单', center_cols=(0, 4)))

add('<h2>2.3 明确未纳入 v1.0.0 的内容（不计入本次验收）</h2>')
p('以下条目在冲刺初期规划中出现，但最终未纳入 v1.0.0，特此逐项列明，不计入本次交付与验收范围：① 第 2 关「低温样本库」与第 3 关「主控信号塔」；② 主菜单、关卡选择、设置、暂停、失败重试、结算评级、制作名单 7 个 UMG 界面；③ 关卡解锁、最佳用时、能量与评级存档；④ 配置表驱动的关卡新增流程；⑤ 3 首循环 BGM 与扩充至 12 条以上的 SFX；⑥ 8 名外部玩家测试报告与 20 分钟性能测试表；⑦ 公网托管下载链接（GitHub Release 或网盘镜像）。未纳入的原因包括：C++ 迁移占用了本轮主要开发周期；单关打磨与安装发布需优先保证；期末课业与元旦假期压缩了联调与测试时间。上述条目作为后续版本规划保留，不在本次交付范围之内。')

# ------------------------------------------------------------------ 3
add('<h1>三、三周冲刺计划与当前执行状态</h1>')
p('冲刺周期为 2026 年 12 月 11 日至 2027 年 1 月 1 日（元旦），共 22 天。项目组每周一、周四 21:00 进行 30 分钟同步会议，内容为：上一阶段完成情况、当日任务计划与当前阻塞问题；每日结束前保持 main 分支处于可运行状态。12 月 31 日不安排新功能，作为功能冻结后的缓冲与修正时间；1 月 1 日（第 16 周课堂）为展示、答辩与最终交付日期。')
add(tbl(
    ['阶段 / 日期', '工作重点', '检查点', '当前状态（12-16）与负责人'],
    [
        ('第 1 周\n12/11–12/17\n范围收敛与独立化',
         '将三关计划调整为单关完整版；将 Content/Python 的玩法完整迁入 C++（Core / Nav / Parts / Workshop）；补齐透明材质与 HUD；Windows Shipping 打包；Inno Setup 安装程序；44 项内置自测。',
         'v1.0.0 安装包生成；安装版自测 44/44；静默安装 24 个文件、616.0 MB；正常启动可进入游戏；静默卸载清空目录。',
         '已完成（12-16 提前完成）\n刘科阳、彭超、彭真昕、刘昊阳'),
        ('第 2 周\n12/18–12/24\n外部测试与问题修复',
         '组织 8 名首次接触项目的玩家各试玩一次（目标为 15 分钟内通关）；整理卡点与问题清单并完成修复；执行 20 分钟连续游玩与性能采样；定稿免安装压缩包与下载页。',
         '外部测试记录 8 份、问题清单 v1；修复全部阻断性问题；20 分钟性能测试记录；压缩包与 SHA-256 定稿。',
         '待执行（计划）\n鲁瑜主测，全员修复'),
        ('第 3 周\n12/25–12/31\nRC、复测与功能冻结',
         '仅修复缺陷，不新增功能；在未安装 UE 的 Windows 10/11 计算机上复测安装、启动、通关与卸载；生成 RC 安装包与最终 SHA-256；答辩彩排与备份录屏；12 月 31 日作为缓冲与修正时间。',
         'RC 安装包；未安装 UE 的计算机复测记录；验收数据定稿；答辩 PPT 与 3 分钟录屏备份。',
         '待执行（计划）\n刘科阳、鲁瑜、彭真昕'),
        ('交付日\n01-01（第 16 周）',
         '课堂现场使用安装包演示第 1 关完整流程与结局；按第四章评分标准进行现场验证；提交安装程序、压缩包、下载页、验收记录与答辩材料。',
         '全部交付物可核对；三分钟现场演示稳定；答辩人分工完成陈述与问答。',
         '交付日\n答辩：刘科阳、彭真昕、鲁瑜'),
    ],
    [2.15, 6.25, 4.9, 3.7], caption='表 5　三周冲刺计划与检查点', center_cols=(3,)))

# ------------------------------------------------------------------ 4
add('<h1>四、验收测试：怎样算成功，怎样算失败</h1>')
p('验收分为两部分：一是截至制作日已实际执行并通过的构建指标（见 4.5 节与附录 A3）；二是答辩前需现场或由外部人员执行的体验、性能与安装测试。评分标准围绕“安装 → 独立启动 → 完整通关 → 规则正确 → 运行稳定”制定，不将未交付的关卡或界面计入达标范围，也不将尚未测试的项目记为通过。')
add('<!--PAGEBREAK-->')
add(tbl(
    ['档位', '判定标准（可观察、可计数）'],
    [
        ('90 分以上\n超出预期\n90–100',
         '① 在未安装 UE 的干净 Windows 10/11 x64 计算机上运行安装程序，安装完成并首次启动总耗时 ≤3 分钟；桌面与开始菜单快捷方式可用；无需安装 Python、VS 运行库或 Epic 客户端即可进入关卡；断网条件下可正常游玩；卸载完成后安装目录为空。\n'
         '② 无需攻略或开发者提示，15 分钟内完成一次完整通关（打开补给箱取得武器 → 清除蟹潮 → 再次开箱取得晶体 → 装入插槽 → 旋转四面镜 → 试射 → 开门 → 走廊 → 观看结局独白），无阻断性问题、无黑屏、无崩溃。\n'
         '③ 规则与附录 A1 完全一致：未安装晶体或初始镜向试射失败；标准解能量轨迹为 4→3→2→4→3→2，接收器 2/4 点亮并开门；连续 30 次重复试射结论一致；同一发内同一晶体仅充能一次；接收器仅 1 点能量时不开门；PULSE 读数与光束分段同步。\n'
         '④ 1080p 默认画质连续游玩 20 分钟（含反复开箱与至少两轮蟹潮），平均帧率 ≥60 fps、1% low ≥45 fps，进程内存 <3.5 GB，无崩溃、无阻断性错误。\n'
         '⑤ 8 名首次接触项目的玩家中 ≥6 人可在 15 分钟内独立通关，≥5 人“单次停滞超过 3 分钟”的次数 ≤1，≥4 人表示愿意再次游玩。\n'
         '⑥ 内置自测输出 AFTERGLOW_CPP_VALIDATED 44/44；字幕无缺字、不遮挡关键信息；场景无默认材质；开箱、转镜、装槽、受击与开门均有清晰的声画反馈。'),
        ('80 分以上\n达标\n80–89',
         '① 可在未安装 UE 的干净计算机上安装并启动；20 分钟内可通关，期间至多需要 1 次口头提示；无崩溃及需重启的阻断性问题。\n'
         '② 内置自测 44/44；关键规则正确（未安装晶体失败、晶体 +2 且上限 4、接收器 ≥2 开门、1 点能量不开门）；重复试射结论一致。\n'
         '③ 20 分钟连续游玩平均 ≥50 fps，偶发掉帧不影响判定；HUD 与字幕完整可读；画面无明显穿模或默认材质。\n'
         '④ 安装或卸载过程可能需手动关闭残留进程，或首次启动超过 10 秒；外部 8 人中 ≥4 人可在 20 分钟内通关。\n'
         '⑤ 存在 1 处偶发非阻断问题（例如字幕延迟 0.5 秒或被家具轻微遮挡），可通过 R 恢复且不影响通关。'),
        ('60–79 分\n部分达标',
         '需要开发者提示才能完成关键步骤（找不到补给箱、不知道装入晶体、不会旋转镜面）；或通关过程中出现 1 次可绕过的卡死；或 20 分钟平均帧率低于 45 fps 但未崩溃；或外部 8 人中仅 2–3 人通关；或自测存在 1–2 项非关键失败；或卸载后残留部分游戏文件；或 HUD、字幕存在缺字、遮挡但仍可辨认。'),
        ('60 分以下\n未达标',
         '无法在未安装 UE 的计算机上安装或启动；或无法完成第一关完整流程；或光路规则错误（晶体可重复充能、反射不扣能量、1 点能量即可开门等）；或课堂演示出现崩溃、卡死、黑屏；或画面大量使用默认材质、UI 仅为占位；或在文档中将未交付的关卡、界面或测试数据记为已完成。'),
    ],
    [2.3, 14.7], caption='表 6　最终成品验收评分口径'))

add('<p style="margin-top:4pt;">表 7 将评分标准拆分为可逐项核对的测试用例。T1、T2、T3、T8 任一项不通过，整体不能评为 80 分以上；T6、T7 需在第 2 周完成，若届时未执行，整体不能评为 90 分以上。</p>')
add('<!--PAGEBREAK-->')
add(tbl(
    ['编号', '测试项', '测试方法', '通过阈值', '现状（12-16）', '负责人'],
    [
        ('T1', '干净计算机安装与卸载', '在未安装 UE 的 Windows 10/11 x64 计算机上运行安装程序，启动并进入关卡，再执行卸载。', '≤3 分钟完成安装并启动；快捷方式可用；无需管理员权限；卸载后安装目录为空。', '本机静默安装、启动与卸载已通过；未安装 UE 的计算机待第 3 周复测', '刘科阳'),
        ('T2', '第一关全流程', '从启动游戏开始，在无提示条件下完成：开箱取武器 → 清蟹潮 → 取晶 → 装槽 → 转四面镜 → 试射 → 开门 → 走廊 → 结局独白。', '15 分钟内完成；无开发者介入；无卡死、黑屏；目标与提示文本随进度正确切换。', '内置自测覆盖各环节并全部通过（44/44）；完整人工通关待外部测试阶段执行', '鲁瑜'),
        ('T3', '光路规则边界', '分别测试未装晶体、初始镜向、标准解 [0,0,1,1]、接收器仅 1 点、同一发二次穿过同一晶体；连续 30 次试射并记录能量。', '标准解 4→3→2→4→3→2 且 30/30 一致；未装晶体失败；1 点不开门；同晶体同发只充能一次；PULSE 与光束同步。', 'check_rules 与 120 个编辑期检查点通过；44 项内建自测包含规则检查', '彭超'),
        ('T4', '补给箱与战斗', '首次开箱、二次开箱各 5 次；记录武器、晶体、泰迪熊结果；触发至少一轮蟹潮，用两把武器各清场一次，并测试受击与生命归零。', '首轮出武器、次轮出晶体；一轮蟹潮 16 只且可清空；受击 −20、清波回血 100；归零提示 R 重来后状态复位。', '内置自测覆盖开箱状态机与蟹潮生成；双武器与数值需人工测试确认', '彭超'),
        ('T5', 'HUD 与独白', '依次触发开局、读日志、开箱、蟹潮、取晶、装槽、结局 7 个叙事节点；检查目标、准星、提示、血量与能量读数。', '7 条字幕均出现且时长 4.5–5.5 s；无缺字、不重叠准星；目标、E 提示与 PULSE 读数正确。', '安装版启动截图与内置自测通过', '刘昊阳'),
        ('T6', '20 分钟连续运行', '1080p 默认画质连续游玩 20 分钟，含反复开箱与至少两轮蟹潮，记录帧率与内存。', '平均 ≥60 fps、1% low ≥45 fps、内存 <3.5 GB；无崩溃、无过热降频导致的持续卡顿。', '尚未执行（计划第 2 周 12/19–12/22）', '彭超'),
        ('T7', '外部玩家可用性', '8 名未接触项目的玩家各自独立试玩 1 次，记录是否通关、用时、卡点与再次游玩意愿。', '≥6 人 15 分钟内通关；≥5 人单次停滞超过 3 分钟的次数 ≤1；≥4 人愿意再次游玩。', '尚未执行（计划第 2 周 12/18–12/24）', '鲁瑜'),
        ('T8', '包体完整性与可重复性', '核对 SHA-256、压缩包展开目录、pak 中的动态资源（WBP_GPTMonologue、材质、音频、枪口特效）；在另一目录解压并启动，运行内置自测。', 'SHA-256 与 SHA256SUMS.txt 一致；压缩包解压后即可启动；内置自测 44/44；关键资源均在包内。', '包体与 SHA-256 已校验；另一目录启动待第 3 周复核', '刘科阳'),
    ],
    [1.0, 2.05, 4.4, 4.85, 3.35, 1.35], caption='表 7　必测用例与通过阈值', center_cols=(0, 5), table_class='data compact'))

add('<h2>4.5 制作日已执行的验证</h2>')
p('截至 12 月 16 日，已执行并通过的验证包括：C++ Development 与 Shipping 目标编译链接；Shipping 配置下的 cook、stage 与 pak；安装版内置自测 44/44；静默安装（24 个文件、616.0 MB）、启动与卸载验证；120 个 PIE 检查点、check_rules 与 SHA-256 校验。尚未执行的项目包括：8 名外部玩家测试、20 分钟性能测试、未安装 UE 的计算机复测以及另一目录解压启动（T1、T6、T7、T8），均不计为通过。')

# ------------------------------------------------------------------ 5
add('<h1>五、风险评估</h1>')
p('本里程碑的主要挑战在于范围控制、运行时迁移、打包发布与测试需在 22 天内并行完成。下表按实际状态记录已发生的风险、处理措施、剩余风险与负责人。')
add(tbl(
    ['编号', '风险与是否发生', '影响', '应对、结果与剩余风险', '负责人'],
    [
        ('R1', '规划范围过大：三周内需完成 3 个关卡与 7 个 UMG 界面，超出团队可用工时。\n已发生。', '高', '12/16 调整范围：确定为单关完整版、C++ 独立化与安装发布；第 2、3 关与 7 个 UI 移出 v1.0.0。核心的可安装、可通关目标得以实现，但关卡与界面数量不足构成主要缺口。', '刘科阳'),
        ('R2', '玩法依赖编辑器 Python，打包版无法交互；Shipping 版本剥离 Actor Label，运行时无法按名称查找对象。\n已发生并已解决。', '高', '将约 4,100 行玩法迁移至 C++；通过 AfterglowActorMap.inl 按对象名解析 735 个场景 Actor；Shipping 内置自测 44/44 并在安装版验证通过。', '刘科阳'),
        ('R3', '构建链失败：中文工程路径导致 PCH 查找异常；MSVC / UBT 缺少 NETFXSDK 依赖；链接与目标元数据写入失败。\n已发生并已解决。', '高', '使用 ASCII 目录联接 E:\\AfterglowLink 规避中文路径；补齐本机 AutoSDK；手动完成链接与元数据写入后复用 stage 产物；当前可重复编译打包。', '刘科阳'),
        ('R4', 'C++ 迁移引入规则回归：能量、晶体、镜面或开门判定与原 Python 实现不一致。\n未发生（持续监控）。', '高', '光路逻辑仅保留 C++ 一份实现；check_rules、120 个 PIE 检查点与 44 项内置自测共同约束；标准解按事件逐项核对能量。', '彭超'),
        ('R5', '干净计算机安装或运行失败：缺少 VC++ 运行库、SmartScreen 拦截、首次着色器编译耗时过长、默认中文目录等。\n已部分验证，风险仍存在。', '高', '安装程序采用当前用户安装至英文目录，无需管理员权限；本机静默安装、启动与卸载已通过。尚未在未安装 UE 的计算机上复测，列入第 3 周 T1。', '刘科阳'),
        ('R6', '性能不达标：16 只蟹怪寻路与粒子、透明材质叠加导致帧率下降。\n尚未实测。', '中', '蟹怪对象池上限为 16；透明材质仅用于镜片、镜面与瓶体；第 2 周执行 20 分钟实测；若平均帧率低于 50 fps，优先降低 Bloom 与粒子效果，其次降低分辨率。', '彭超'),
        ('R7', '期末课业与元旦假期叠加，外部测试与修复窗口被压缩。\n可能发生。', '中', '第 2 周集中测试，第 3 周仅修复缺陷并保留 12/31 作为缓冲；各项任务均设置备份负责人；不填写未经实测的测试结果，未执行项目如实标注。', '鲁瑜、全员'),
        ('R8', '交付内容与课程预期存在差距（仅 1 个关卡、无 7 屏菜单），可能影响答辩评价。\n已发生。', '中', '文档中如实标注范围；现场演示集中展示单关完整流程、光路规则、双武器与蟹潮战斗及 HUD 与独白；以完成度弥补内容数量，并准备范围调整原因说明。', '刘科阳、彭真昕'),
        ('R9', '下载页仅为本地文件，未部署公网托管，缺少在线访问入口。\n已发生。', '中', '安装包、压缩包、SHA-256 与下载页可离线分发；公网托管列入 12/30 前的可选项，当前不记为已完成。', '鲁瑜'),
    ],
    [1.0, 4.45, 1.05, 8.35, 2.15], caption='表 8　里程碑 2 风险评估与状态', center_cols=(0, 2), table_class='data compact'))

# ------------------------------------------------------------------ 6
add('<h1>六、贡献者与分工</h1>')
p('分工按“每人一条主线”划分，避免多人同时修改同一关卡或同一模块。C++ 运行时与打包发布由刘科阳负责；光路与战斗数值由彭超负责；场景与材质由彭真昕负责；HUD、独白与交互由刘昊阳负责；QA 与文档由鲁瑜负责。下表列出各成员每周工作重点与交付责任，不统计工时。')
add(tbl(
    ['成员', '角色', '第 1 周（12/11–17）', '第 2 周（12/18–24）', '第 3 周（12/25–31）', '交付责任'],
    [
        ('刘科阳', '项目负责人\n系统 / 运行时 / 发布',
         '负责 C++ 运行时整体架构与 Core / Nav / Parts / Workshop 迁移；Actor 映射与 44 项内置自测；Shipping 打包、安装程序与发布文档；Git 提交与版本标签。',
         '协调性能测试与外部测试；修复阻断性缺陷；核对安装包与脚本；准备干净计算机复测环境。',
         'RC 冻结、干净计算机复测、SHA-256 定稿、答辩主讲与现场演示。',
         'D1、D7–D9、\nD11、D12'),
        ('彭超', '玩法程序\n光路与战斗',
         '核对光路规则（能量、晶体、镜面、接收器）；蟹怪导航、波次与双武器参数；check_rules 与边界用例。',
         '双武器与蟹潮平衡调整；修复碰撞、卡位与弹道问题；性能实测并调整对象池与特效。',
         '缺陷修复与回归测试；数值收尾；负责答辩中的玩法说明。',
         'D2、D4、D5'),
        ('彭真昕', '关卡与美术',
         '完成夜班实验室场景调整；材质与透明镜片、镜面、瓶体；冷暖灯光与 HUD 视觉统一。',
         '根据外部测试反馈修复穿模、过暗或过亮及材质瑕疵；补充结局段灯光。',
         '资源清点与风格统一；负责答辩中的美术与关卡说明。',
         'D3、D2（美术）、\n答辩材料'),
        ('刘昊阳', '交互与 UI',
         'HUD 文案与布局，准星、血量与提示联调；WBP_GPTMonologue 触发与字幕时长；补给箱与准星提示。',
         '修复交互提示与流程卡点；在外部测试中观察玩家操作；整理 HUD 问题清单。',
         'HUD 与独白回归测试；交互缺陷收尾；备份演示录制。',
         'D2（交互）、D6'),
        ('鲁瑜', 'QA / 文档',
         '复核 120 个 PIE 检查点与 check_rules；交付说明、发布说明、下载页与 SHA256SUMS；协助核对视觉规范。',
         '组织 8 名外部玩家测试，记录用时、卡点与再次游玩意愿；整理问题清单 v1；记录 20 分钟性能数据。',
         '验收报告定稿；发布页与下载说明；负责答辩中的测试数据说明。',
         'D6（字幕校对）、\nD10、D11、D12'),
    ],
    [1.25, 2.05, 4.4, 4.05, 3.55, 1.7], caption='表 9　团队成员三周分工', table_class='data compact'))

p('答辩按“每次 2–3 人、全学期每人至少参加一次”的原则安排：里程碑 1 由刘科阳、彭超、刘昊阳参加；本次由刘科阳、彭真昕、鲁瑜参加，其中彭真昕与鲁瑜为首次答辩。至此全体 5 名成员均完成至少一次答辩。')
add(tbl(
    ['里程碑', '日期', '答辩人', '现场分工'],
    [
        ('里程碑 1（游戏原型）', '2026-11-27', '刘科阳、彭超、刘昊阳', '整体目标与方案；标准解链路演示；交互、HUD 与失败反馈。'),
        ('里程碑 2（最终成品，本次）', '2027-01-01\n（第 16 周 · 元旦）', '刘科阳、彭真昕、鲁瑜', '刘科阳：最终架构、C++ 运行时、安装与发布；彭真昕：单关内容、美术材质与视听；鲁瑜：验收测试、规则校验与范围调整说明。'),
    ],
    [3.2, 2.35, 3.95, 7.5], caption='表 10　本学期答辩安排（每人至少一次）', table_class='data compact'))

# ------------------------------------------------------------------ 7
add('<!--PAGEBREAK-->')
add('<h1>七、里程碑指南对照与交付状态</h1>')
p('按课程的里程碑指南逐项对照如下，供交付前核对；“证据来源”列指向本文件或交付包中可检查的内容。未达到指南期望的部分按实际情况列出。')
add(tbl(
    ['指南要求', '本组实际情况', '证据来源'],
    [
        ('版本功能完整，包含相当数量关卡和 UI', '已交付 1 个完整可通关关卡（夜班实验室，8–15 分钟流程）、常驻 HUD、7 条独白字幕，以及补给箱、双武器、蟹潮、四面镜光路与开门结局的完整流程。第 2、3 关与 7 屏 UMG 界面未交付，属于本次明确缺口，已如实列明。', 'D2–D7；表 3；2.3 节'),
        ('游戏制作完成并测试打磨', 'C++ 独立版安装后内置自测 44/44；编辑期 120 个检查点与 check_rules 通过；安装版实机启动截图确认 HUD 与 3D 渲染正常；透明镜片、镜面与冷底暖光材质统一。8 名外部玩家测试与 20 分钟性能实测安排于 12/18–12/24，目前尚未取得数据。', 'D11；4.5 节；附录 A3'),
        ('交付可执行文件与安装程序，互联网玩家可直接安装', 'Windows x64 Shipping 可执行文件、Inno Setup 安装程序（427.3 MB）、免安装压缩包（453.2 MB）、静态下载页与 SHA-256；本机静默安装、启动与卸载均已通过。尚未部署公网托管，也未在未安装 UE 的第二台计算机上复测，已列为 T1 与 R9。', 'D8–D10；表 7；附录 A3'),
        ('期末答辩有打磨与美感，粗糙作品低于 60 分', '资源集中用于单关完成度：透明材质、月夜冷暖光、HUD 与 7 条字幕、开箱、转镜、试射与蟹潮的声画反馈；12/29 后功能冻结，仅修复缺陷。范围缺口如实说明，已交付部分以安装后可完整游玩为标准完成。', '表 3；第五章；2.3 节'),
    ],
    [3.85, 10.05, 3.1], caption='表 11　里程碑指南对照表'))

p('<b>交付状态（制作日 2026-12-16）：</b>☑ 安装程序 Afterglow_Setup_v1.0.0.exe　☑ 免安装压缩包 Afterglow_Portable_v1.0.0.zip　☑ C++ 独立运行时与 44/44 内置自测　☑ 下载页与 SHA-256　☑ Git 标签 v1.0.0　□ 未安装 UE 的干净计算机复测（第 3 周）　□ 8 名外部玩家测试记录（第 2 周）　□ 20 分钟性能测试记录（第 2 周）　□ 公网下载链接（可选）。')
p('本文件依据 2026-12-16 的 v1.0.0 实际构建编写并定稿：已完成事实不再变更；第 2、3 周产生的测试结果统一记录于《验收报告》，不修改本文件中标注为未执行的项目。第 17 组 · 余光计划小组。', cls='note')

# ------------------------------------------------------------------ appendix
appendix = []
a = appendix.append
a('<p style="font-size:14pt;font-weight:bold;color:#14272F;margin-top:2pt;margin-bottom:4pt;">附录 A　光路规则、操作键位与已执行验证</p>')
a('<p>本关采用统一的光路能量规则：每次在发射器按 E 试射，光束从 4 点能量出发；每经一面镜反射 −1；每颗新晶体在同一发内首次被光束经过 +2，上限 4；同一发内再次经过同一晶体不再充能；接收器到达能量 ≥2 时点亮并打开维修门；能量 ≤0 则光束终止。按 R 可将整关重置至初始状态，因此每次试射前无需手动清除光束。</p>')
a(tbl(
    ['关卡', '镜面数', '晶体数', '初始朝向\n[M0,M1,M2,M3]', '标准解朝向\n[M0,M1,M2,M3]', '标准解能量轨迹（逐事件）', '到达接收器', '有效反射'],
    [
        ('第 1 关\n夜班实验室', '4', '1', '[1,0,0,1]', '[0,0,1,1]', '4 → 3 → 2 → 4 → 3 → 2', '2 / 4', '4 次'),
    ],
    [2.0, 1.0, 1.0, 1.9, 1.9, 6.0, 1.6, 1.6], caption='表 A1　夜班实验室标准解（接收器 ≥2 开门）', center_cols=(1, 2, 3, 4, 6, 7)))
a('<p class="note">说明：轨迹中 4 为试射初始能量；两次反射后降至 2，经过唯一一颗晶体回充到 4（+2 且不超过上限 4），再经两面镜降到 2 到达接收器，2 ≥ 2 点亮并开门。若未安装晶体，光束在到达接收器前能量耗尽；若只以 1 点到达接收器则不开门。</p>')
a(tbl(
    ['操作', '按键 / 输入', '触发条件与说明'],
    [
        ('移动', 'W / A / S / D', '相对视角水平移动；可在桌面、箱顶、货架、机箱与地面行走与站立，不能穿过墙体或关闭的门。'),
        ('转向 / 瞄准', '鼠标移动', '固定第一人称，眼高 22 cm，水平 FOV 91°，有限俯仰；鼠标灵敏度分 8 档。'),
        ('跳跃', '空格', '起跳后可越过矮障碍并落在家具 / 箱体顶面；具备土狼时间与跳跃缓冲；靠近泵台会触发抛物线弹射。'),
        ('开枪', '鼠标左键', '仅手持武器时生效：M1911 单发直射（间隔 0.22 s），Ray Gun 范围爆炸（间隔 0.34 s）；准星指向决定弹道，遇墙停止。'),
        ('交互', 'E', '开补给箱抽奖、拾取奖品、装备武器、拾取晶体、把晶体装入插槽、旋转镜面 90°、试射发射器、读取值班记录。'),
        ('重来', 'R', '立即重置到关卡初始状态：位置、朝向、镜面朝向 [1,0,0,1]、补给箱、晶体携带 / 安装状态、血量恢复 100 与蟹潮清空。'),
        ('提示', 'H', '按当前进度轮换提示：未取得晶体 / 携带晶体 / 已安装晶体三档，只提示下一步可做的事。'),
        ('灵敏度', '[ / ]', '降低 / 提高鼠标灵敏度，屏幕即时提示当前百分比；默认 100%。'),
    ],
    [2.0, 2.4, 12.6], caption='表 A2　操作键位（v1.0.0 实际支持；无暂停菜单，关闭窗口即退出）'))
a('<!--PAGEBREAK-->')
a(tbl(
    ['验证项目', '实际结果（2026-12-16）', '证据 / 位置'],
    [
        ('C++ 编译与链接', 'Afterglow 模块 Development 与 Shipping 目标通过；Shipping 可执行文件 158.3 MB。', 'Source/Afterglow；Afterglow/Binaries/Win64/Afterglow-Win64-Shipping.exe'),
        ('Shipping 打包', 'BUILD SUCCESSFUL；pak 395.5 MB；WBP_GPTMonologue、M_Workshop_*、WorkshopAudio、NW_MuzzleFX 均打入包内。', 'Afterglow/Content/Paks/Afterglow-Windows.pak'),
        ('安装版自测', 'Afterglow.exe -AfterglowSelfTest 输出 AFTERGLOW_CPP_VALIDATED 44/44。', '会话 / 对象解析 / 光路 / 交互装槽 / 转镜 / 试射 / 通关 / 补给箱 / 移动跳跃 / 独白 / 蟹潮 / HUD 绘制'),
        ('静默安装 / 卸载', '安装 24 个文件、616.0 MB；正常启动 1280×720 窗口标题与 HUD 正确；卸载后安装目录清空。', '交付/Afterglow_Setup_v1.0.0.exe；交付/Afterglow_Windows_Shipping_v1.0/'),
        ('规则与编辑期校验', 'check_rules.py 通过；validate_workshop.py 输出 AFTERGLOW_WORKSHOP_VALIDATED 120 checkpoints。', 'UE游戏/Afterglow/check_rules.py；Content/Python/validate_workshop.py'),
        ('发布产物', 'Setup exe 427.3 MB、zip 453.2 MB；SHA-256 见交付/SHA256SUMS.txt。', '交付/ 目录；交付/下载页.html'),
    ],
    [2.3, 8.7, 6.0], caption='表 A3　截至制作日已执行的验证与证据'))
a('<h2>A.4 复核步骤（答辩现场 3 分钟版）</h2>')
a('<p style="text-align:left;">① 安装与启动：双击 Afterglow_Setup_v1.0.0.exe，按向导完成后从桌面快捷方式启动；应出现窗口标题「余光计划：最后一束光」与常驻 HUD。</p>')
a('<p style="text-align:left;">② 自测：在安装目录执行 Afterglow.exe -AfterglowSelfTest，打开 %LOCALAPPDATA%\\Afterglow\\Saved\\AfterglowCppSelfTest.txt，应有 44 行 PASS 且无 FAIL。</p>')
a('<p style="text-align:left;">③ 规则：进入关卡，开箱取武器并清蟹潮，二次开箱取晶体，按 E 装入插槽，把四面镜调到 [0,0,1,1]，对发射器按 E；PULSE 读数应为 4→3→2→4→3→2，接收器 2/4 点亮并开门。</p>')
a('<p style="text-align:left;">④ 卸载：在 Windows「设置 → 应用」中卸载，确认 %LOCALAPPDATA%\\Programs\\Afterglow 已清空；免安装 zip 可解压到另一目录重复步骤 ①–③。</p>')
a(f'<p style="text-align:center;font-size:8.6pt;color:#{MUTED};margin-top:10pt;">第 17 组 · 余光计划小组　｜　刘科阳、彭超、彭真昕、刘昊阳、鲁瑜　｜　2026-12-16</p>')

full = f'<html><head><meta charset="utf-8"/><style>{CSS}</style></head><body>{"".join(parts)}</body></html>'

doc = Document()
sec = doc.sections[0]
sec.page_width = Cm(21.0)
sec.page_height = Cm(29.7)
sec.left_margin = Cm(2.0)
sec.right_margin = Cm(2.0)
sec.top_margin = Cm(1.9)
sec.bottom_margin = Cm(1.7)

hp = sec.header.paragraphs[0]
hp.text = '《余光计划：最后一束光》 · 里程碑 2 文档：最终成品 · 第 17 组'
hp.alignment = AL.RIGHT
for r in hp.runs:
    r.font.name = CN
    r.font.east_asia_name = CN
    r.font.size = Pt(8)
    r.font.color.rgb = RGBColor(0x5C, 0x72, 0x76)
sec.footer.add_page_number(
    '余光计划小组 · 第 17 组　｜　里程碑 2：最终成品　｜　第 {PAGE} 页 / 共 {NUMPAGES} 页',
    AL.CENTER,
    text_format={'font_size': 8, 'font_east_asia': CN, 'font_ascii': 'Arial', 'color': MUTED})

def force_break(chunk):
    c = chunk.lstrip()
    if c.startswith('<h1'):
        return c.replace('<h1', '<h1 style="page-break-before:always; margin-top:0;"', 1)
    if c.startswith('<p'):
        m = re.match(r'<p([^>]*)>', c)
        attrs = m.group(1)
        if 'style="' in attrs:
            attrs = attrs.replace('style="', 'style="page-break-before:always;', 1)
        else:
            attrs = attrs + ' style="page-break-before:always;"'
        return c[:m.start()] + '<p' + attrs + '>' + c[m.end():]
    return '<div style="page-break-before:always;">' + c + '</div>'


def insert_chunks(chunks, break_first=False):
    total = 0
    for ci, chunk in enumerate(chunks):
        if not chunk.strip():
            continue
        html_chunk = chunk
        if (break_first and ci == 0) or (ci > 0):
            html_chunk = force_break(chunk)
        res = doc.insert_html(f'<html><head><meta charset="utf-8"/><style>{CSS}</style></head><body>{html_chunk}</body></html>')
        print('chunk', ci, 'blocks', len(res), 'warnings', getattr(res, 'warnings', None), flush=True)
        total += len(res)
    return total


import re
main_chunks = ''.join(parts).split('<!--PAGEBREAK-->')
total = insert_chunks(main_chunks, break_first=False)
app_chunks = ''.join(appendix).split('<!--PAGEBREAK-->')
total += insert_chunks(app_chunks, break_first=True)
print('total blocks', total, flush=True)

out = Path('E:/ChaoXing/AfterglowBuild/milestone2_final.docx')
doc.save(str(out))
print('SAVED', out, out.stat().st_size, flush=True)
