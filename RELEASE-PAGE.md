# 0.0.2-rc · P4.18.26 验收候选（预发布）

> **状态：`0.0.2-rc` 是预发布（Pre-release），不是稳定正式版。**
> 本预发布只提供最新 P4.18.26 候选包与校验清单；P4.18.25、P4.18.24、P4.17 回滚包不随本预发布提供，也不提交到仓库 Git。
> 既有 `0.01-rc` Release 保留不删除；两个 Release 的 P4.18.26 ZIP 是相同的已验收字节。

- 仓库：<https://github.com/DokiOnjouji/xb2-duo>
- 安装、校验与回滚：[INSTALL.md](https://github.com/DokiOnjouji/xb2-duo/blob/main/INSTALL.md)
- 版本索引：[CHANGELOG.md](https://github.com/DokiOnjouji/xb2-duo/blob/main/CHANGELOG.md)
- 验收证据索引：[evidence/README.md](https://github.com/DokiOnjouji/xb2-duo/blob/main/evidence/README.md)

## 下载（0.0.2-rc 预发布）

| 用途 | 文件（点击下载） | 大小 | SHA-256 |
|---|---|---:|---|
| **P4.18.26 最新候选** | [0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip](https://github.com/DokiOnjouji/xb2-duo/releases/download/0.0.2-rc/0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip) | 40,109,810 B | `07088f960fcee7f3ccb6928dbf2ca86b4afd70f26df6c5d321611a9c4860fa11` |
| 校验清单 | [SHA256SUMS.txt](https://github.com/DokiOnjouji/xb2-duo/releases/download/0.0.2-rc/SHA256SUMS.txt) | 452 B | 文件本身 SHA-256 `64ea0777ee4fecdf8dbd4148e567fe3746999cebd40c36581dc9526a4de94036`；内容含 P4.18.26 包与模块摘要 |

- 包内模块：`dualscreen/modules/android-arm64-v8a/0100F3400332C000.so`，**237,832 B**，SHA-256 `36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf`。
- 包文件为已验收候选的原始字节，未重新构建、未重新打包。ZIP 共 400 个成员，在 40 MiB 硬上限内。
- 预发布资产只包含 `.26` ZIP 与 `SHA256SUMS.txt`；回滚包不提供下载。

PowerShell 校验：

```powershell
(Get-FileHash -Algorithm SHA256 -LiteralPath '0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip').Hash.ToLower()
# 07088f960fcee7f3ccb6928dbf2ca86b4afd70f26df6c5d321611a9c4860fa11
```

模块哈希校验和下载后模块核对见 [INSTALL.md](https://github.com/DokiOnjouji/xb2-duo/blob/main/INSTALL.md)。

## 兼容性

- 适用游戏：Xenoblade Chronicles 2 **日版 3.0.1**，Title ID `0100F3400332C000`，build `A1B349C65F6EC42D`，Android arm64-v8a。
- 已在正式 **Peanuts 0.2.3**（`dev.nxnative.android.peanuts`，200300）与 **Eden Duo 1.4.2**（`dev.igawa6.edenduo`，34585356）上完成实机验收，设备为 Retroid Pocket Duo Lite Plus / Android 16。Peanuts QA 0.2.2.1 不是 `.26` 的验收宿主。
- 只导入 `.dsmod.zip` 插件包；不安装或替换宿主 APK，不修改宿主 ABI、游戏存档、游戏内存或游戏内容。保留 DLC 1..6、Update 3.0.1 和现有存档。
- 同一时间只启用一个双屏 Companion/Add-on；不依赖玩家定位、运行时坐标、额外 APK、host-sim 或 WSL。

## P4.18.26 更新内容

### 搜索 hidden 过滤修复

- 根因：`.24` 及更早版本中，资料列表按可见 `doc-index` 过滤，但“搜索全库”/首页搜索/旧搜索页仍直接查询完整 P1 索引；本体全库原始 7,972 条，第一页第一条是 hidden“首页”。
- `xc2-local/guide-catalog.json` 规则含本体 hidden 93 条 + 伊拉 hidden 8 条，共 **101 条**。资料页可见集合 `doc-index.bin` 为 **8,833 条**，P1 原始索引为 8,934 条；两者的差集恰好是这 101 条。
- 资料首页搜索、搜索全库、本体/伊拉切换、攻略分类搜索、键盘实时预览、分类计数和搜索结果分页/滑动统一经 `xm_search_page()` 读取同一可见成员集合；hidden ID 在计入总数和分页前被跳过。
- `.25` 修复了搜索索引未过滤的问题（本体 7,972→7,879 条/788 页，伊拉 962→954 条）；`.26` 将同一可见性谓词提升为共享 `xm_doc_entry_visible()`，在 `open_detail()` 与 `open_detail_from_map()` 再进行入口校验，拒绝时先于状态写入。索引不可用时失败关闭，不回退原始 P1 数据。
- 关键数据结果：本体全库 7,972→**7,879**，伊拉全库 962→**954**；本体攻略 248→**155**，伊拉攻略 39→**31**；101/101 条 hidden 逐项断言通过。
- 双端实测：`shouye`（来源 ID 1“首页”）和 `zxzdr`（伊拉 ID 4194“珍稀种敌人”）键盘预览与结果均为 **0**；`zmc`（捉迷藏）与 `lcgl`（10 个可见攻略章节）可搜索、打开详情并返回原结果页，页码/分类上下文保持。

### 资料页功能

资料页现为离线只读的本地资料浏览器，与地图功能解耦；首页共 **13 个分类**，合计 **8,833 条可见资料**：

| 分类 | 条目数 | 说明 |
|---|---:|---|
| 任务 / 攻略 | 421 | 全部 421；筛选为任务 235、攻略 170、版本更新 16。 |
| 异刃 | 118 | 保留既有分类与独立入口，详情分章节/附页。 |
| 敌人 | 1,200 | 按真实地区与普通/稀有字段组织，普通 1,095 / 稀有 105。 |
| 宝箱 | 663 | 资料页内的地区/地图/点位导航和本地标记入口。 |
| 采集点 | 364 | 资料页内的地区/地图/点位导航和九列表格。 |
| NPC | 920 | 按真实地区与既有“性别·人种”字段组织。 |
| 物品 / 武器 | 3,976 | 物品 2,573（11 类）与武器 1,403（32 类）分开浏览；物品只显示源数据存在的稀有度，武器不伪造稀有度。 |
| 商店 | 87 | 分类浏览与详情。 |
| 佣兵团 | 274 | 分类浏览与详情。 |
| 打捞点 | 41 | 资料页内的地区/地图/点位导航与完整源表。 |
| 牵绊对话 | 73 | 分类浏览与详情。 |
| 挑战战斗 | 27 | 保留源结构，展示本地星级难度与 SPECIAL BATTLE 字段。 |
| 花的零件 | 669 | 按本地“种类”字段分类（20 个命名类 + 未标注）。 |

- 资料首页有“搜索全库”入口；分类列表有固定筛选、分页和搜索；详情按真实章节/表格组织。搜索/列表/详情和返回保持原分类与页码。
- 采集点/打捞点/宝箱提供“资料分类 → 地区 → 地图列表 → 地图/标点”导航；宝箱、采集点、打捞点的地图弹窗可直接显示完整内容。返回时保留来源分类、地图/楼层与页码；从地图点位进入完整资料后，顶部返回恢复来源弹窗。
- 部分资料无地图点位时显示明确提示，不跳到错误地图；无源字段时不伪造稀有度、图片或数值。

### 保持不变的 P4.17 地图能力

- 90 张离线底图、地图标点筛选与弹窗、采集点九列网格、打捞点完整源表、宝箱五列表格与本地“已打开/未打开”手动状态继续保留；本地标记只写宿主插件配置，不写游戏存档。
- 缩放聚合/拆分继续使用 1.80× / 1.70× 滞回；不增加 16/32/64 自适应网格或缩放宽条。
- 94 个 P4.17 冻结地图成员与 17 个冻结地图源/工具/规格文件保持逐字节一致；`doc-index.bin` 与 `salvage-tables.bin` 在当前包内分别保持 `a6b4c985…703aeb` 与 `22fc9f8d…b85230`。
- 不恢复定位/跟随，不依赖玩家定位、运行时坐标、游戏内存或游戏存档。

## 验证结果

| 检查 | 结果 |
|---|---|
| 独立构建 A/B | ZIP 与模块逐字节一致：ZIP 40,109,810 B / `07088f96…860fa11`；模块 237,832 B / `36ae0d8b…0331cf` |
| `tests/verify_p4.py` | **44/44 PASS** |
| `tests/verify_p418_changes.py` | **38/38 PASS** |
| `tests/verify_p418_search_filter.py` | **25/25 PASS**；101 条逐项断言通过；Test-first 在实现前为 22/24 |
| 数据 / 搜索计数 | 本体全库 7,879/788 页、伊拉全库 954/96 页、本体攻略 155/16 页、伊拉攻略 31/4 页，hidden 命中 0 |
| 正式 Peanuts 0.2.3 实机 | PASS：活动版本 `.26`、模块/资源匹配；搜索、hidden 0、`zmc`/`lcgl` 详情返回、第 2/16 页保持、地图与弹窗烟测通过 |
| Eden Duo 1.4.2 实机 | PASS：活动 load 目录仅 `.26`、模块/资源匹配；同一组搜索与既有功能检查通过 |
| 设备完整性 | Peanuts 2 份存档、Eden persist 与 7 份系统/用户存档测试前后哈希一致；游戏存档未被插件改写 |
| 终态 | Peanuts 完成并退出后才启动 Eden；最终 Peanuts 无进程，Eden 正常退出模拟回到 `MainActivity` |

- 首次实机验收报告与 101 条数据审计：[20261231-p418-p26-search-surface-audit/REPORT.md](https://github.com/DokiOnjouji/xb2-duo/blob/main/evidence/20261231-p418-p26-search-surface-audit/REPORT.md)、[FILTER-AUDIT.md](https://github.com/DokiOnjouji/xb2-duo/blob/main/evidence/20261231-p418-p26-search-surface-audit/FILTER-AUDIT.md)。
- 收尾重导与双端实机验收：[20261231-p418-p26-device-import-acceptance/REPORT.md](https://github.com/DokiOnjouji/xb2-duo/blob/main/evidence/20261231-p418-p26-device-import-acceptance/REPORT.md)、[人工验收清单](https://github.com/DokiOnjouji/xb2-duo/blob/main/evidence/20261231-p418-p26-device-import-acceptance/MANUAL-CHECKLIST.md)。
- 完整证据路径与校验：[证据索引](https://github.com/DokiOnjouji/xb2-duo/blob/main/evidence/README.md)。

## 回滚与历史版本

### 回滚包（不随 0.0.2-rc / 0.01-rc 预发布提供）

以下三个包只保留在文档记录中，不上传到 GitHub Release / Git；回滚时请使用此前保留的原验收 ZIP，先核对大小、ZIP SHA-256 和模块 SHA-256。

| 目标 | 包名 | ZIP 大小 | ZIP SHA-256 | 模块大小 | 模块 SHA-256 | 原始验收宿主 |
|---|---|---:|---|---:|---|---|
| P4.18.25 | `0100F3400332C000-XC2JP-1.1.0-map-preview.25.dsmod.zip` | 40,109,710 B | `2d9b82dff9c64241727284b4e56d09b36a205d9fe721ced98129acca9f41bbe9` | 237,608 B | `75275cd9c151d2be8b9b94c9d05c45f340ba528789f6cd7ae2dec14cac6bf6ba` | 正式 Peanuts 0.2.3、Eden Duo 1.4.2 |
| P4.18.24 | `0100F3400332C000-XC2JP-1.1.0-map-preview.24.dsmod.zip` | 40,109,961 B | `ba15c458045f9bf8aa2cdad801cf7cb6f4012e4c5736aba6378a88a4941807c1` | 237,960 B | `88107886f803ddcc5befb6ce8d09ae9387b973330a8bd21a2badf937ffc03813` | 正式 Peanuts 0.2.3、Eden Duo 1.4.2 |
| P4.17 | `0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip` | 40,055,754 B | `a8498dd631a8dc45833b058ecbaab8b493f3cf608331af3a70e8c73f5996caff` | 172,984 B | `d2235540a808cd5dee0cbd8afb5fedc18573394a75dd6542cb6aa9e91a9b3f32` | Peanuts QA 0.2.2.1、Eden Duo 1.4.2 |

### 回滚操作

1. 在游戏内正常保存并退出游戏；关闭正在运行的 Peanuts 游戏 / Eden 模拟，不要删除 DLC、Update 或存档。确认只启用一个双屏 Companion。
2. **Peanuts 正式版 0.2.3（回 P4.18.25 或 P4.18.24）**：把保留的目标 ZIP 放到设备 `Download` 并核对上表哈希；用正式包内置官方控制接口执行 `cmd=companion do=install`（路径替换为目标 ZIP），确认 `installed.json`/ Companion 显示目标版本。若提示同版本已有不同构建，先按界面只移除当前双屏 Companion，再安装目标 ZIP。正式 Peanuts 0.2.3 没有恢复 P4.17 的原始验收支持；P4.17 回滚使用原 Peanuts QA 0.2.2.1。
3. **Peanuts QA 0.2.2.1（仅回 P4.17）**：在 QA 的 Companion / Add-ons UI 选择 `…preview.17.dsmod.zip` 安装；或使用其同版内置控制接口。不要在正式 Peanuts 0.2.3 上把 `.17` 当作已验证回滚目标。
4. **Eden Duo 1.4.2（回 P4.18.25、P4.18.24 或 P4.17）**：正常退出模拟 → 长按游戏卡 → 附加项 → 仅删除当前 `.26` 这一行 → `＋ 安装` → `Dual screen mods` → 在 DocumentsUI 选择保留的目标 ZIP（如 `.25`、`.24` 或 `.17`）→ 确认只存在目标版本这一行 → 返回详情用原自定义配置启动。DLC 1..6 与 Update 3.0.1 不动。
5. 启动后辅助屏页眉版本应变为目标版本。回滚只更换双屏插件；不重装宿主 APK，不删游戏、DLC、Update 或存档。回滚包不在 `0.0.2-rc` 或 `0.01-rc` 的下载链接中。
6. 重新升级回 `.26` 时按 [INSTALL.md](https://github.com/DokiOnjouji/xb2-duo/blob/main/INSTALL.md) 选择当前 Release ZIP；无需重装 APK 或清存档。

### P4.18.25 搜索 hidden 过滤修复

2026-12-31。搜索全库、资料首页搜索、分类搜索和键盘预览改用 `doc-index` 可见成员过滤；修复搜索仍可看到 101 条 hidden 的问题。数据结果：本体全库 7,972→7,879、伊拉全库 962→954、本体攻略 248→155、伊拉攻略 39→31；`shouye` 与 `zxzdr` 为 0，`zmc`/`lcgl` 正常。保留作回滚基线。

### P4.18.24 返回与弹窗回归修正

2026-12-31。修复从地图点位打开资料详情后顶部返回未恢复来源弹窗的问题，并完成宝箱/采集点/打捞点完整弹窗及资料页分类/分页回归修正；已由正式 Peanuts 0.2.3 与 Eden Duo 1.4.2 验收。保留作回滚基线。

### P4.17 地图与宝箱基线

2026-12-30。宝箱五列表格与本地“已打开/未打开”手动状态；缩放聚合/拆分（1.80× / 1.70× 滞回）；采集点九列网格。原始实机验收宿主为 Peanuts QA 0.2.2.1 与 Eden Duo 1.4.2。

### P4.16 宝箱本地手动状态

2026-12-30。宝箱本地“已打开/未打开”手动状态（67 个 31 位块，仅写插件本地配置），不含缩放拆分。ZIP 40,052,798 B，SHA-256 `20972f92ee8e7acba2d26a3ea6aaa6b2c1aa0145baf48b8dd2308e154e2a3ba0`；模块 168,672 B，SHA-256 `2110cdef029b51c6e73310c95914be769e8d6743846a8eee86cdb4703996736d`。保留作历史回滚基线，不随本预发布提供。

### P4.15 九列弹窗稳定基线

2026-12-30。采集点/宝箱九列网格基线，不含本地手动状态和缩放拆分。ZIP 40,032,688 B，SHA-256 `bc3b849379d79de87d19374eccf86637b5895b8fbeb5bac13683669ed3b03659`；模块 158,728 B，SHA-256 `070a20703446f09c086a0f14ee2298baa23169881a42ce5a7bc22f4cdcacd919`。保留作历史回滚基线，不随本预发布提供。

### 1.1.0-map-preview.1–.14 — 早期预览

早期 P4 本地预览迭代；当前不提供下载。

## 已知边界

- 仅提供预发布；当前没有稳定正式版 Release 承诺。`0.0.2-rc` 只含 `.26` ZIP 与校验清单，回滚包请保留此前原验收件。
- 不恢复玩家定位、运行时坐标、地图人物追踪、任务追踪、内存/存档读写或额外 APK；无运行时坐标时不能声称人物位置/自动跟随。
- 物品稀有度仅在源记录含 `稀有度` 字段时显示；P4.18 回归审计记录到 2,573 条物品中有 552 条源记录没有该字段，因此无徽章，未伪造稀有度。武器 1,403 条源记录无稀有度字段，界面不显示也不伪造。
- 采集点/打捞点的“同一坐标多条目”没有真实数据样本可触发；已验证的是不同真实标点的完整弹窗和单点/集合路径。地图资料条目无对应点位时显示明确提示。
- `release_usable:false` 保留在包内资源 manifest 中；上游资源来自项目维护者指定的 `xc2-local`（<https://xenoblade2.cn/>）。本预发布不额外声明上游资源的再分发授权。

## 发布说明

- 仓库 `main` 保存 P4.18.26 源码、规格、测试、实现说明、双端验收报告和证据索引；**不提交 `.dsmod.zip`、`.so`、`out/` 或 `build-release/`**。
- 新发布 `0.0.2-rc` 提供 `.26` 包与为本次发布生成的 `SHA256SUMS.txt`；既有 `0.01-rc` 保留其原始 `.26` 资产和校验清单。P4.18.25、P4.18.24、P4.17 的包名/大小/哈希与回滚步骤保留在文档中，不作为 `.26` 资产上传。
- 源码、测试、资料页实现与证据覆盖：`native/`、`tools/`、`tests/`、`docs/P418-*`、`evidence/20261231-p418-p26-*`；实现说明入口见 [P4.18 资料页设计](https://github.com/DokiOnjouji/xb2-duo/blob/main/docs/P418-DOCS-IA-AND-VISUAL-DESIGN.md)。
- P4.18.26 候选包保持原验收字节；发布收尾不改功能、不重新构建、不重新打包、不重新安装。完整验证历史、实机日志和截图见 [证据索引](https://github.com/DokiOnjouji/xb2-duo/blob/main/evidence/README.md)。
