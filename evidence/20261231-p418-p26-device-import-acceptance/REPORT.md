# P4.18.26 双端导入与实机验收报告

日期：2026-12-31（Asia/Hong_Kong）  
设备：Retroid Pocket Duo Lite Plus（`8707947a`，Android 16）  
候选：`0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip`  
顺序：Peanuts 0.2.3 完成验收并退出 → Eden Duo 1.4.2 导入/验收并退出模拟。  
限制：本轮未重新构建、未修改代码/候选包、未使用 host-sim/WSL、未重启掌机。

## 结论

**PASS。** 本轮通过 ADB 重新推送 `.26`，在正式 Peanuts 0.2.3 走官方 `companion do=install`，在 Eden Duo 1.4.2 走正常 Add-ons UI 文件选择器，两端活动模块均为 `.26`，模块哈希与给定候选一致；随后的双端实机验收全部通过。

**导入性质说明（避免误解）：** 本轮开始时设备已经是上一轮成功验收留下的 `.26`，不是 `.25`。因此：

- Peanuts 的重新导入返回 `ok=true`、`pending=false`、`changed=false`，消息明确为 `1.1.0-map-preview.26 is installed already ... Nothing changed.`。
- Eden 经正常 DocumentsUI 重新选择同一 `.26` ZIP 后，附加项列表仍只有一个 `.26` 行，`load/` 仍只有 `.26` 目录。
- 这证明本轮重导的幂等性和活动 `.26` 状态；本轮不是再次执行 `.25→.26` 的版本变更。原始 `.25→.26` 验收记录见 [上一轮安装验收报告](../20261231-p418-p26-search-surface-audit/REPORT.md)。

| 验收项 | 结果 |
|---|---|
| 活动模块版本 `.26`、模块 SHA-256 与候选一致 | **PASS** |
| 搜索全库/首页搜索/本体与伊拉/攻略分类/键盘预览统一排除 101 个 hidden | **PASS** |
| `shouye`、`zxzdr` 预览与结果为 0，不能打开 hidden | **PASS** |
| 可见 `zmc`、`lcgl` 命中、详情打开、返回原结果页并保留分类/页码 | **PASS** |
| 资料地图三级导航、宝箱/采集点/打捞点弹窗、物品/武器入口不受影响 | **PASS** |
| Peanuts 退出后 Eden，最终 Peanuts 无进程、Eden 退出模拟回 MainActivity | **PASS** |
| 截图、操作日志、安装状态、persist/存档完整性、人工验收报告 | **PASS** |

## 候选与活动安装状态

给定候选 SHA-256 由本轮本地计算复核：

- ZIP：40,109,810 B，SHA-256 `07088f960fcee7f3ccb6928dbf2ca86b4afd70f26df6c5d321611a9c4860fa11`
- 模块：237,832 B，SHA-256 `36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf`
- 本轮再次 `adb push` 到 `/sdcard/Download/`，设备端 ZIP SHA-256 与候选一致：`07088f96…860fa11`（[传输与设备哈希](peanuts/raw/01-push-and-sha.txt)）。

| 宿主 | 活动版本 | 活动模块 SHA-256 | 附加安装/资源核对 |
|---|---|---|---|
| Peanuts 0.2.3（`dev.nxnative.android.peanuts`，200300） | `installed.json` / `package.json` / 界面均为 `1.1.0-map-preview.26` | `36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf`，与候选一致 | `ok=true`、`changed=false`；`doc-index` `a6b4c985…703aeb`、`salvage-tables` `22fc9f8d…b85230` 与候选一致 |
| Eden Duo 1.4.2（`dev.igawa6.edenduo`，34585356） | `XC2DuoP4MapPreviewCompanion-1.1.0-map-preview.26`；`package.json` version 为 `.26` | `36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf`，与候选一致 | `load/` 仅 `.26` 一个目录；两份资源哈希与候选一致 |

证据：

- Peanuts：[本轮重导前的 `.26` 状态](peanuts/raw/00-state-before-reimport.txt)、[重导后的 installed.json 与包版本](peanuts/raw/metadata-baseline.txt)、[完整 ctl 响应](peanuts/raw/03-ctl-status.json)、[活动 package.json](peanuts/raw/04-package-json.txt)。
- Eden：[重导前的 `.26` 加载目录与模块](eden/raw/00-before-reimport.txt)、[重导后的版本/模块/资源/persist/存档基线](eden/raw/metadata-baseline.txt)、[活动 package.json](eden/raw/package-json.txt)。
- 汇总：[install-verification.json](install-verification.json)。

### Eden 正常 UI 导入路径

[Eden 主界面](eden/shots/e26i-00-eden-home.png) → [游戏详情](eden/shots/e26i-01-details.png) → [重导前 .26 附加项](eden/shots/e26i-02-addons-before.png) → [安装类型](eden/shots/e26i-03-install-dialog.png) → [选择 Dual screen mods](eden/shots/e26i-04-dual-screen-selected.png) → [DocumentsUI](eden/shots/e26i-05-file-picker.png) → [搜索 `map-preview.26`](eden/shots/e26i-07-picker-results-26-keyboard.png) → [唯一 ZIP 结果](eden/shots/e26i-08-picker-result-26.png) → [选择后](eden/shots/e26i-09-after-select.png) → [返回附加项，仍是单个 .26 行](eden/shots/e26i-10-addons-after-import.png)。重导前后附加项截图 PNG SHA-256 相同，无重复行/目录。

## 1. 101 条 hidden 与搜索入口

本轮对给定 `.26` 候选重新运行只读搜索/路径门禁：[verify-p418-search-filter.json](verify-p418-search-filter.json)，**25/25 PASS**；逐条规则清单 [hidden-rule-101.tsv](hidden-rule-101.tsv) 共 101 行。

- 本体 93 + 伊拉 8 = **101**；P1 原始 8,934、可见 `doc-index` 8,833；hidden 与 `doc-index` 交集 **0**。
- 101 条逐项断言 **101/101**：每条在 P1、均不在 `doc-index`；以其名称查原始 P1 能命中，过滤后不含该 ID 且 hidden 总数为 0。
- 过滤后计数：本体全库 **7879** / 788 页、伊拉全库 **954** / 96 页、本体攻略 **155** / 16 页、伊拉攻略 **31** / 4 页。
- 本次设备实测：
  - 搜索全库：Peanuts [7879 条 · 第 1/788 页](peanuts/shots/p26i-02-search-all-empty.png)；Eden [7879 条 · 第 1/788 页](eden/shots/e26i-19-search-all.png)，首屏均无“首页”。
  - 资料首页搜索入口：[Peanuts 资料首页](peanuts/shots/p26i-01-docs-home.png)；[Eden 资料首页](eden/shots/e26i-18-docs-home.png)。
  - 本体/伊拉切换与攻略分类：Peanuts [本体 155 条](peanuts/shots/p26i-10-guide-group.png) / [伊拉 31 条](peanuts/shots/p26i-19-torna-guide.png)；Eden [本体 155 条](eden/shots/e26i-27-guide-group.png) / [伊拉 31 条](eden/shots/e26i-36-torna-guide.png)。
  - 键盘实时预览与分组计数调用同一个过滤函数；静态断言确认无第二套原始 P1 查询旁路。

### 重点 hidden 实测为 0

| hidden | Peanuts 0.2.3 | Eden 1.4.2 |
|---|---|---|
| 来源 ID 1“首页”，`shouye` | [键盘预览 0](peanuts/shots/p26i-03-keyboard-shouye-zero.png) → [结果 0](peanuts/shots/p26i-04-search-shouye-zero.png)，无可打开行 | [键盘预览 0](eden/shots/e26i-20-keyboard-shouye-zero.png) → [结果 0](eden/shots/e26i-21-search-shouye-zero.png) |
| 伊拉 hidden ID 4194“珍稀种敌人”，`zxzdr` | [键盘预览 0](peanuts/shots/p26i-20-keyboard-zxzdr-zero.png) → [结果 0](peanuts/shots/p26i-21-search-zxzdr-zero.png) | [键盘预览 0](eden/shots/e26i-37-keyboard-zxzdr-zero.png) → [结果 0](eden/shots/e26i-38-search-zxzdr-zero.png) |

### 可见资料与返回上下文

| 项目 | Peanuts 0.2.3 | Eden 1.4.2 |
|---|---|---|
| `zmc` → 捉迷藏 | [预览](peanuts/shots/p26i-05-keyboard-zmc.png) → [结果](peanuts/shots/p26i-06-search-zmc.png) → [详情](peanuts/shots/p26i-07-zhuomicang-detail.png) → [返回原结果](peanuts/shots/p26i-08-search-zmc-back.png) | [预览](eden/shots/e26i-22-keyboard-zmc.png) → [结果](eden/shots/e26i-23-search-zmc.png) → [详情](eden/shots/e26i-24-detail-zmc.png) → [返回原结果](eden/shots/e26i-25-search-zmc-back.png) |
| `lcgl` → 10 可见章节 | [预览](peanuts/shots/p26i-11-keyboard-lcgl.png) → [结果 10 条](peanuts/shots/p26i-12-search-lcgl.png) → [详情](peanuts/shots/p26i-13-guide-detail.png) → [返回原结果](peanuts/shots/p26i-14-search-lcgl-back.png) | [预览](eden/shots/e26i-28-keyboard-lcgl.png) → [结果 10 条](eden/shots/e26i-29-search-lcgl.png) → [详情](eden/shots/e26i-30-guide-detail.png) → [返回原结果](eden/shots/e26i-31-search-lcgl-back.png) |
| 攻略分类第 2/16 页 | [第 2 页](peanuts/shots/p26i-16-guide-page2.png) → [详情](peanuts/shots/p26i-17-guide-page2-detail.png) → [返回仍第 2 页](peanuts/shots/p26i-18-guide-page2-back.png) | [第 2 页](eden/shots/e26i-33-guide-page2.png) → [详情](eden/shots/e26i-34-guide-page2-detail.png) → [返回仍第 2 页](eden/shots/e26i-35-guide-page2-back.png) |
| 正常资料 421/170 | [421](peanuts/shots/p26i-29-docs-task-guide-bucket.png)、[170](peanuts/shots/p26i-30-docs-guide-170.png) | [421](eden/shots/e26i-46-docs-task-guide.png)、[170](eden/shots/e26i-47-docs-guide-170.png) |

- 返回页与对应搜索结果页截图 PNG SHA-256 全部相同：`zmc`、`lcgl`、第 2/16 页，Peanuts/Eden 各 3 组；另验证清空查询回第 1 页、Eden 重导前后附加项，共 9 组。见 [search-return-checks.json](search-return-checks.json)。
- `lcgl` 的 10 条均为“流程攻略/第一章…最终章”；隐藏“流程攻略”（ID 3362）不在结果中。

## 2. 地图和弹窗快速复核

两端都通过实际点击完成“资料分类 → 地区 → 地图列表 → 指定地图”，并打开指定标点弹窗；本轮未执行任何宝箱标记写入。

| 项目 | Peanuts 0.2.3 | Eden 1.4.2 |
|---|---|---|
| 宝箱单点 556 | [截图](peanuts/shots/p26i-22-chest-556.png) | [截图](eden/shots/e26i-39-chest-556.png) |
| 204/213 集合同格列表 | [截图](peanuts/shots/p26i-23-chest-cluster.png) | [截图](eden/shots/e26i-40-chest-cluster.png) |
| 204 完整弹窗 | [截图](peanuts/shots/p26i-24-chest-204.png) | [截图](eden/shots/e26i-41-chest-204.png) |
| 采集点完整九列表 | [截图](peanuts/shots/p26i-25-collect.png) | [截图](eden/shots/e26i-42-collect.png) |
| 打捞点完整表 | [截图](peanuts/shots/p26i-26-salvage.png) | [截图](eden/shots/e26i-43-salvage.png) |
| 物品分类入口 | [截图](peanuts/shots/p26i-27-item-categories.png) | [截图](eden/shots/e26i-44-item-categories.png) |
| 武器分类入口 | [截图](peanuts/shots/p26i-28-weapon-categories.png) | [截图](eden/shots/e26i-45-weapon-categories.png) |

## 3. 操作日志、安装状态与存档完整性

- Peanuts：操作日志 **108 条**（32 张截图），[actions.jsonl](peanuts/actions.jsonl)，[原始 logcat](peanuts/raw/logcat-test-tail.txt)。
- Eden：操作日志 **149 条**（51 张截图，含导入和一次启动重试），[actions.jsonl](eden/actions.jsonl)，[原始 logcat](eden/raw/logcat-test-tail.txt)，[退出后 3000 行日志](eden/raw/eden-log-tail-3000-after-exit.txt)。
- Peanuts 重导后与测试后模块、两份资源、2 份游戏存档哈希逐项一致；Eden 重导后与测试后模块、两份资源、persist、7 份系统/用户存档哈希逐项一致。安装后/测试后的原始记录：
  - [Peanuts 安装后](peanuts/raw/metadata-baseline.txt) / [测试后](peanuts/raw/metadata-after-tests.txt)
  - [Eden 安装后](eden/raw/metadata-baseline.txt) / [测试后](eden/raw/metadata-after-tests.txt)
- Peanuts 活动模块 `36ae0d8b…0331cf`、Eden 活动模块 `36ae0d8b…0331cf`，均等于给定候选模块哈希。
- Peanuts `installed.json` 与两端活动 `package.json` 的 version 均为 `1.1.0-map-preview.26`。
- 汇总：[install-verification.json](install-verification.json)。

## 4. 串行终态与过程备注

- Peanuts 先完成：先调用官方 `game do=stop` 正常停止游戏，再关闭宿主；确认无 `dev.nxnative.android.peanuts` 进程后才启动 Eden。[Peanuts 终止用 ctl](peanuts/raw/31-stop-ctl.txt)、[Peanuts 终态](peanuts/raw/32-final-state.txt)。
- Eden 后完成：通过正常侧边菜单“退出模拟”返回 MainActivity；[退出菜单](eden/shots/e26i-48-exit-menu.png)、[退出后主界面](eden/shots/e26i-49-eden-home-after-exit.png)。
- 最终设备记录：[raw/device-state-final.txt](raw/device-state-final.txt)：Eden 为 `MainActivity`（PID 22611），Peanuts 无进程；临时 `stay_on_while_plugged_in=15` 已恢复为基线 `0`。
- 本轮开始阶段设备处于 USB Bootloader（PID `4EE2`），ADB 不可见；未执行任何重启/刷写，用户手动将掌机退出 Bootloader 后继续验收。重启/刷写命令均未由本轮执行。
- Eden 第一次“开始→确认”后仍留在游戏详情页；按既有启动流程重试后进入 `EmulationActivity`/标题，随后载入存档。[第一次确认后](eden/shots/e26i-13-title.png)（实际仍为详情页）、[重试启动对话框](eden/shots/e26i-14-start-dialog-retry.png)、[标题](eden/shots/e26i-15-title.png)、[游戏世界](eden/shots/e26i-17-game-world.png)、[辅助屏 `.26`](eden/shots/e26i-17-companion.png)。这是既有启动现象，不影响 `.26` 模块/搜索验收。
- 本轮只停止过 Peanuts/Eden 两个相关宿主以完成串行操作，未清理其他后台；测试中可用内存约 4.6 GB，无需清理后台。
- 未重新构建、未修改代码/候选包；本轮重新执行的是只读搜索门禁和实机导入验收。

## 证据索引

- [本轮 search hidden 门禁（25/25）](verify-p418-search-filter.json) / [门禁文本](verify-p418-search-filter.txt)
- [本轮 101 条 hidden 规则清单](hidden-rule-101.tsv)
- [安装状态与完整性](install-verification.json)
- [截图返回/重导一致性哈希](search-return-checks.json)
- [人工验收清单](MANUAL-CHECKLIST.md)
- [Peanuts 操作日志](peanuts/actions.jsonl) / [截图目录](peanuts/shots/) / [原始记录](peanuts/raw/)
- [Eden 操作日志](eden/actions.jsonl) / [截图目录](eden/shots/) / [原始记录](eden/raw/)
- [全部证据 SHA-256 清单](SHA256SUMS.txt)
