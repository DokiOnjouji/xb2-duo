# P4.18.26 搜索 hidden 过滤收口验收报告

日期：2026-12-31（Asia/Hong_Kong）  
版本：`1.1.0-map-preview.26`  
设备：Retroid Pocket Duo Lite Plus（`8707947a`，Android 16）  
顺序：正式 Peanuts 0.2.3 → 官方停止游戏并关闭宿主 → Eden Duo 1.4.2 正常 UI 导入 → 复测 → 正常退出模拟。  
约束：未使用 host-sim/WSL；未重启掌机；ADB 串行；未清理无关后台；未重装除本候选以外的组件。

## 结论

**PASS。新候选 `.26` 已完成双构建、静态门禁、安装和双端实机复测；最终无 FAIL 项。**

`.25` 的资料首页搜索、搜索全库、本体/伊拉切换、攻略分类、键盘实时预览、计数和翻页已经统一使用可见 `doc-index` 过滤。本轮静态路径审计未发现这些搜索入口存在漏路；同时发现一处详情边界的防御缺失：`open_detail()` 自身不校验可见性（当前依赖上游搜索先过滤），且 `open_detail_from_map()` 在拒绝前会写入目标状态。`.26` 将同一个可见性谓词应用到搜索结果与两个详情入口，从而把“不可见、不可打开”的规则闭环。

| 收口项 | 结果 |
|---|---|
| 所有搜索入口/计数/键盘/分页统一过滤 | **PASS** |
| 101 条 hidden（本体 93 + 伊拉 8）逐条不可见断言 | **PASS（101/101）** |
| 来源 ID 1“首页” 与伊拉 hidden ID 4194“珍稀种敌人” 搜索为 0 | **PASS** |
| 正常 `zmc`/`lcgl` 可搜索、打开、返回，分类/页码保持 | **PASS** |
| 详情入口独立可见性兜底（`open_detail` 与 `open_detail_from_map`） | **PASS** |
| 地图三级导航、宝箱/采集点/打捞点弹窗、物品/武器入口烟测 | **PASS** |
| 双构建、SHA-256、安装完整性、存档保护和最终退出状态 | **PASS** |

## 新候选与双构建

| 项目 | 值 |
|---|---|
| 候选 ZIP | `0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip` |
| ZIP 大小 / SHA-256 | **40,109,810 B** / `07088f960fcee7f3ccb6928dbf2ca86b4afd70f26df6c5d321611a9c4860fa11` |
| 模块大小 / SHA-256 | **237,832 B** / `36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf` |
| ZIP 成员 | 400；在 40 MiB 硬上限内 |
| 独立构建 A/B | ZIP 与模块逐字节一致；A 已发布到 `plugins-p4/out/`，并同步到标准发布镜像 |
| `verify_p4.py` | **44/44 PASS** |
| `verify_p418_changes.py` | **38/38 PASS** |
| `verify_p418_search_filter.py` | **25/25 PASS** |
| 固定资源 | `doc-index.bin` `a6b4c985…703aeb`；`salvage-tables.bin` `22fc9f8d…b85230`，内容未变 |
| 冻结边界 | 94 个地图成员与 17 个地图源/工具/规格文件继续通过原有冻结校验 |

构建证据：[dual-build.json](build/dual-build.json)、[artifact-hashes.tsv](build/artifact-hashes.tsv)、[source-delta.json](build/source-delta.json)、[源码哈希](build/source-files.sha256)、A/B 的 `build/` 记录。

### Test-first 与修复结果

- 加强门禁先写后修：产品修改前在 `.25` 数据上 **22/24**，失败项为“共享可见性谓词未导出”和“`open_detail()` 无可见性校验”；101 条数据断言和全部分页遍历已通过。见 [preimplementation-verify.json](preimplementation-verify.json)。
- 独立静态审计又发现 `open_detail_from_map()` 会先写 `doc_target_id`；已把校验前移到状态变更之前并新增断言。
- 最终门禁 **25/25**，其中 101 条逐项断言全部通过；所有 `p1_query_init/set_text/next` 遍历仅存在于 `xm_search_page()`。
- 实现细节见 [CHANGES.md](CHANGES.md)。

## 数据与 101 条 hidden

规则文件 `xc2-local/guide-catalog.json`：本体 hidden **93** + 伊拉 hidden **8** = **101**。

- P1 原始 8,934 个唯一 ID；可见 `doc-index` 8,833 个唯一 ID；两者差集恰好 101 个 hidden，`doc-index` 中 hidden 命中 **0**。
- 101 条逐条断言：每条在 P1 内、不在 `doc-index`、原始名称查询命中、过滤后不含、过滤后 hidden 总数 0；结果 **101/101**。明细在 [verify-p418-search-filter.json](verify-p418-search-filter.json) 的 `per_hidden_assertions`，ID/名称在 [hidden-rule-101.tsv](hidden-rule-101.tsv)。
- 本体/伊拉全库：7972→**7879** / 962→**954**；攻略分类：248→**155** / 39→**31**；全部 8,833 条可见资料保留。
- 完整分页遍历（每页 10）：本体全库 **788 页**（末页9）、伊拉全库 **96 页**（末页4）、本体攻略 **16 页**（末页5）、伊拉攻略 **4 页**（末页1）；页集合完整、互斥、有序且 hidden=0。
- `首页` ID 1 原始 1→0；`珍稀种敌人` ID 4194 原始 1→0；`流程攻略` 原始 11→10（仅移除隐藏 ID 3362）；`捉迷藏` 1→1（ID 3226）；`普通核心水晶` 1→1（ID 8564）。
- 完整审计：[FILTER-AUDIT.md](FILTER-AUDIT.md)。

## 实机环境与安装

| 宿主 | 版本与身份 | `.26` 安装/导入 | 安装后核对 |
|---|---|---|---|
| Peanuts | `dev.nxnative.android.peanuts` 0.2.3（200300），正式包，不是 QA 宿主 | 正式包自带 `dev.peanuts.ctl.Command` 的 `cmd=companion do=install`，读取设备 `/sdcard/Download/` 的候选 ZIP | `installed.json` 为 `.26`；活动模块 `36ae0d8b…0331cf`；资源哈希匹配 |
| Eden Duo | `dev.igawa6.edenduo` 1.4.2（34585356） | 正常游戏详情→附加项→安装→`Dual screen mods`→DocumentsUI 搜索 `map-preview.26`→唯一 ZIP→导入 | `load/0100F3400332C000/` 仅 `.26`；模块 `36ae0d8b…0331cf`；资源哈希匹配 |

- 推送设备端 ZIP SHA-256 与候选一致：`07088f96…860fa11`（[Peanuts 传输/SHA 记录](peanuts/raw/01-push-and-sha.txt)）。
- Peanuts 安装响应：[02-install-ctl.txt](peanuts/raw/02-install-ctl.txt)；拉到前台后的 installed/module 核对：[03-installed-after-foreground.txt](peanuts/raw/03-installed-after-foreground.txt)。
- Eden 导入链：[导入前 .25](eden/shots/re26-02-addons-before.png) → [安装类型](eden/shots/re26-03-install-type-dialog.png) → [选择 Dual screen mods](eden/shots/re26-04-dual-screen-selected.png) → [DocumentsUI 搜索](eden/shots/re26-07-picker-results-26-keyboard.png) → [唯一 .26 文件](eden/shots/re26-08-picker-results-26.png) → [导入后 .26 附加项行](eden/shots/re26-10-addons-after-import.png)。
- 详细安装/模块/资源/存档校验：[install-verification.json](install-verification.json)。

## 1. 搜索入口全覆盖与实机计数

| 入口 | 静态路径结论 | Peanuts 实机 | Eden 实机 |
|---|---|---|---|
| 资料首页搜索 | `home_search_rect` → `open_doc_search` → `SC_BOOK` → `xm_search_page` | [搜索全库 7879/788](peanuts/shots/r26-02-search-all-empty.png) | [搜索全库 7879/788](eden/shots/re26-18-search-all-empty.png) |
| 搜索全库 | `render_book`/`tap_book` 都调用过滤后的 `xm_search_page` | [资料首页](peanuts/shots/r26-01-docs-home.png) | [资料首页](eden/shots/re26-17-docs-home.png) |
| 本体/伊拉切换 | edition 传入结果与键盘；切换时归零 offset | [伊拉攻略 31](peanuts/shots/r26-19-torna-guide-group.png) | [伊拉攻略 31](eden/shots/re26-35-torna-guide-group.png) |
| 攻略分类搜索 | `book_group` 过滤；分类计数同样查询过滤后的结果 | [本体 155/16页](peanuts/shots/r26-10-search-guide-group.png) | [本体 155/16页](eden/shots/re26-26-search-guide-group.png) |
| 键盘实时预览 | 使用 `sp->input` + 当前 edition/group；仅展示，不可点击行 | [`shouye` 0](peanuts/shots/r26-03-keyboard-shouye-zero.png)、[`zxzdr` 0](peanuts/shots/r26-20-keyboard-zxzdr-zero.png) | [`shouye` 0](eden/shots/re26-19-keyboard-shouye-zero.png)、[`zxzdr` 0](eden/shots/re26-36-keyboard-zxzdr-zero.png) |
| 搜索结果分页/滑动 | `tap_book` 和 `do_swipe` 使用过滤后的 total；offset 在可见集合上推进 | [分类第2/16页](peanuts/shots/r26-16-guide-group-page2.png) | [分类第2/16页](eden/shots/re26-32-guide-group-page2.png) |
| 返回/详情 | 搜索只传回过滤 IDs；`open_detail` 和 `open_detail_from_map` 再做同一可见性拒绝 | `zmc`/`lcgl`/第2页均返回原结果页 | 同左 |

全库本体/伊拉 UI 首屏展示 7879 条/788 页；伊拉分类 31 条；两端静态/数据门禁另证明伊拉全库 954 条。`xm_search_page` 之外没有第二套原始 P1 查询，故所有入口都经同一可见性边界。

## 2. 重点 hidden 与正常资料

| 项目 | Peanuts 0.2.3 | Eden 1.4.2 |
|---|---|---|
| 来源 ID 1“首页” `shouye` | [键盘预览 0](peanuts/shots/r26-03-keyboard-shouye-zero.png) → [结果 0](peanuts/shots/r26-04-search-shouye-zero.png)，无可点击行 | [键盘预览 0](eden/shots/re26-19-keyboard-shouye-zero.png) → [结果 0](eden/shots/re26-20-search-shouye-zero.png) |
| 伊拉 hidden ID 4194“珍稀种敌人” `zxzdr` | [预览 0](peanuts/shots/r26-20-keyboard-zxzdr-zero.png) → [结果 0](peanuts/shots/r26-21-search-zxzdr-zero.png) | [预览 0](eden/shots/re26-36-keyboard-zxzdr-zero.png) → [结果 0](eden/shots/re26-37-search-zxzdr-zero.png) |
| 隐藏 ID 3362“流程攻略” | 未出现在 [`lcgl` 10 条](peanuts/shots/r26-12-search-lcgl.png) 中 | 未出现在 [`lcgl` 10 条](eden/shots/re26-28-search-lcgl.png) 中 |
| `zmc` 可见任务“捉迷藏” | [预览](peanuts/shots/r26-05-keyboard-zmc.png) → [结果](peanuts/shots/r26-06-search-zmc.png) → [详情](peanuts/shots/r26-07-zhuomicang-detail.png) → [返回](peanuts/shots/r26-08-search-zmc-back.png) | [预览](eden/shots/re26-21-keyboard-zmc.png) → [结果](eden/shots/re26-22-search-zmc.png) → [详情](eden/shots/re26-23-zhuomicang-detail.png) → [返回](eden/shots/re26-24-search-zmc-back.png) |
| `lcgl` 可见攻略 | [预览 10](peanuts/shots/r26-11-keyboard-lcgl.png) → [结果 10](peanuts/shots/r26-12-search-lcgl.png) → [详情](peanuts/shots/r26-13-guide-detail.png) → [返回](peanuts/shots/r26-14-search-lcgl-back.png) | [预览 10](eden/shots/re26-27-keyboard-lcgl.png) → [结果 10](eden/shots/re26-28-search-lcgl.png) → [详情](eden/shots/re26-29-guide-detail.png) → [返回](eden/shots/re26-30-search-lcgl-back.png) |
| 第 2/16 页 | [第2页](peanuts/shots/r26-16-guide-group-page2.png) → [详情](peanuts/shots/r26-17-guide-page2-detail.png) → [返回第2页](peanuts/shots/r26-18-guide-page2-back.png) | [第2页](eden/shots/re26-32-guide-group-page2.png) → [详情](eden/shots/re26-33-guide-page2-detail.png) → [返回第2页](eden/shots/re26-34-guide-page2-back.png) |
| 正常资料 421/170 | [421](peanuts/shots/r26-29-docs-task-guide-bucket.png) / [170](peanuts/shots/r26-30-docs-guide-170-list.png) | [421](eden/shots/re26-45-docs-task-guide-bucket.png) / [170](eden/shots/re26-46-docs-guide-170-list.png) |

返回页与对应结果页的 **8 组截图 PNG SHA-256 全部相等**（`zmc`、`lcgl`、第2/16页，各双端一组，另含回到第1页列表的对照），证明搜索词、分类和页码上下文保持。机器对照：[search-return-checks.json](search-return-checks.json)。

## 3. 地图/弹窗/入口快速复核

两端均只读打开以下路径并截图，未执行宝箱标记写入；新增的详情可见性守卫不影响正常可见记录和既有返回链。

| 项目 | Peanuts 0.2.3 | Eden 1.4.2 |
|---|---|---|
| 宝箱 556 完整弹窗 | [截图](peanuts/shots/r26-22-chest-556-full.png) | [截图](eden/shots/re26-38-chest-556-full.png) |
| 204/213 集合同格列表 | [截图](peanuts/shots/r26-23-chest-cluster-list.png) | [截图](eden/shots/re26-39-chest-cluster-list.png) |
| 204 完整弹窗 | [截图](peanuts/shots/r26-24-chest-204-full.png) | [截图](eden/shots/re26-40-chest-204-full.png) |
| 采集点完整九列表 | [截图](peanuts/shots/r26-25-collect-full.png) | [截图](eden/shots/re26-41-collect-full.png) |
| 打捞点完整表 | [截图](peanuts/shots/r26-26-salvage-full.png) | [截图](eden/shots/re26-42-salvage-full.png) |
| 物品分类入口 | [截图](peanuts/shots/r26-27-item-categories.png) | [截图](eden/shots/re26-43-item-categories.png) |
| 武器分类入口 | [截图](peanuts/shots/r26-28-weapon-categories.png) | [截图](eden/shots/re26-44-weapon-categories.png) |

## 4. 完整性、日志与终态

- Peanuts 安装后与测试后模块、`doc-index`、`salvage-tables`、2 份游戏存档哈希全部相同：[基线](peanuts/raw/metadata-baseline.txt) / [测试后](peanuts/raw/metadata-after-tests.txt)。
- Eden 安装后与测试后模块、资源、persist 与 7 份系统/用户存档哈希全部相同：[基线](eden/raw/metadata-baseline.txt) / [测试后](eden/raw/metadata-after-tests.txt)。
- 日志：Peanuts [actions.jsonl](peanuts/actions.jsonl) **108 条**、[logcat](peanuts/raw/logcat-test-tail.txt)；Eden [actions.jsonl](eden/actions.jsonl) **146 条**、[logcat](eden/raw/logcat-test-tail.txt)、[退出后 3000 行日志](eden/raw/eden-log-tail-3000-after-exit.txt)。
- Peanuts：通过官方 `game do=stop` 停止游戏后关闭宿主进程，确认无 `dev.nxnative.android.peanuts` 或游戏子进程；[终态](peanuts/raw/32-final-state.txt) 与 [总体终态](raw/device-state-final.txt)。随后才启动 Eden。
- Eden：通过正常侧边菜单“退出模拟”返回 `MainActivity`；[退出菜单](eden/shots/re26-47-exit-menu.png)、[退出后主界面](eden/shots/re26-48-eden-home-after-exit.png)。终态设备记录：[device-state-final.txt](raw/device-state-final.txt)。
- 设备未重启；无 host-sim/WSL；未清理无关后台。

## 交付与证据入口

- [人工核验清单](MANUAL-CHECKLIST.md)
- [修改报告](CHANGES.md)
- [搜索过滤与 101 条 hidden 数据审计](FILTER-AUDIT.md)
- [101 条 hidden 规则 ID/名称](hidden-rule-101.tsv)
- [安装完整性（版本/模块/资源/存档）](install-verification.json)
- [搜索结果与返回截图哈希对照](search-return-checks.json)
- [双构建记录](build/dual-build.json) / [源码差异](build/source-delta.json) / [产物哈希](build/artifact-hashes.tsv)
- [Peanuts 操作日志](peanuts/actions.jsonl) / [截图目录](peanuts/shots/) / [原始日志与元数据](peanuts/raw/)
- [Eden 操作日志](eden/actions.jsonl) / [截图目录](eden/shots/) / [原始日志与元数据](eden/raw/)
- [全部证据 SHA-256](SHA256SUMS.txt)
