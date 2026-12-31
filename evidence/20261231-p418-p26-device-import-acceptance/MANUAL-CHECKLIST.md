# P4.18.26 双端导入 · 人工验收清单

日期：2026-12-31（Asia/Hong_Kong）  
设备：`8707947a`，Retroid Pocket Duo Lite Plus，Android 16  
给定候选：`0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip`  
ZIP SHA-256：`07088f960fcee7f3ccb6928dbf2ca86b4afd70f26df6c5d321611a9c4860fa11`  
模块 SHA-256：`36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf`

总体结果：**PASS。** 未重新构建、未修改产品代码/候选包、未使用 host-sim/WSL、未重启掌机。

## A. 导入与路径

- [x] 本轮开始时设备已经保留上一轮 `.26` 活动安装；本轮仍重新 `adb push` 同一候选到 `/sdcard/Download/`，设备端 ZIP SHA-256 为 `07088f96…860fa11`。
- [x] Peanuts 通过正式宿主的 `dev.peanuts.ctl.Command` 调用 `cmd=companion do=install path=/sdcard/Download/…map-preview.26.dsmod.zip confirm=true` 重导；返回 `ok=true`、`pending=false`、`changed=false`，说明同版本已安装、未改动。**这是幂等重导，不是新的 `.25→.26` 版本切换。** [完整响应](peanuts/raw/03-ctl-status.json)。
- [x] Eden 通过正常 UI 重导：主界面 → 游戏详情 → 附加项 → 安装 → `Dual screen mods` → DocumentsUI 搜索 `map-preview.26` → 选择唯一 ZIP → 返回。重导前后附加项列表只有一个 `.26` 行、截图 PNG SHA-256 相同。[操作链：导入前](eden/shots/e26i-02-addons-before.png)、[文件选择器](eden/shots/e26i-05-file-picker.png)、[搜索结果](eden/shots/e26i-08-picker-result-26.png)、[导入后](eden/shots/e26i-10-addons-after-import.png)。
- [x] 无 `host-sim`、WSL、刷写或重启命令。设备在本轮开始时处于 Bootloader；已由用户手动退出后继续，未由本代理执行重启。

## B. 活动模块与身份

- [x] Peanuts 宿主为正式包 `dev.nxnative.android.peanuts` 0.2.3（200300）。
- [x] Peanuts `installed.json`、活动 `package.json` 和界面均显示 `1.1.0-map-preview.26`。
- [x] Peanuts 活动模块大小/哈希与给定候选一致，SHA-256 为 `36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf`。[安装基线](peanuts/raw/metadata-baseline.txt)、[package.json](peanuts/raw/04-package-json.txt)。
- [x] Eden 宿主为 `dev.igawa6.edenduo` 1.4.2（34585356）。
- [x] Eden `load/0100F3400332C000/` 仅含 `XC2DuoP4MapPreviewCompanion-1.1.0-map-preview.26`，活动 `package.json` 为 `1.1.0-map-preview.26`，模块 SHA-256 与给定候选一致。[基地状态](eden/raw/metadata-baseline.txt)、[package.json](eden/raw/package-json.txt)。
- [x] 两端 `doc-index.bin` 均为 `a6b4c985…703aeb`，`salvage-tables.bin` 均为 `22fc9f8d…b85230`。

## C. 101 条 hidden 与所有搜索入口

- [x] 本轮只读复跑 `.26` 搜索门禁：`verify-p418-search-filter.py` **25/25 PASS**。[JSON](verify-p418-search-filter.json)、[文本](verify-p418-search-filter.txt)。
- [x] 101 条规则 = 本体 93 + 伊拉 8；[hidden-rule-101.tsv](hidden-rule-101.tsv) 为 101 行。
- [x] 101/101 逐条断言通过：每条在 P1 原始数据中、都不在可见 `doc-index`、用其名称查询原始 P1 可命中、过滤后不含该 ID、过滤后 hidden 命中总数 0。
- [x] `doc-index` 8,833 条，P1 8,934 条；P1−doc-index 恰好为 101 个 hidden，所有可见记录保留。
- [x] 资料首页搜索、搜索全库、本体/伊拉切换、攻略分类、键盘预览、分组计数、分页/滑动都经 `xm_search_page()`；native 内没有第二套 P1 查询。
- [x] Peanuts 搜索全库 [7879 条 · 第 1/788 页](peanuts/shots/p26i-02-search-all-empty.png)；Eden 搜索全库 [7879 条 · 第 1/788 页](eden/shots/e26i-19-search-all.png)。
- [x] 分类计数：Peanuts [本体 155](peanuts/shots/p26i-10-guide-group.png) / [伊拉 31](peanuts/shots/p26i-19-torna-guide.png)；Eden [本体 155](eden/shots/e26i-27-guide-group.png) / [伊拉 31](eden/shots/e26i-36-torna-guide.png)。
- [x] 数据级全页遍历：本/伊拉全库 7879/788、954/96 页，攻略 155/16、31/4 页；页集合完整、互斥、有序且 hidden=0。

## D. hidden 重点与正常可见资料

- [x] `shouye`：Peanuts [预览 0](peanuts/shots/p26i-03-keyboard-shouye-zero.png) → [结果 0](peanuts/shots/p26i-04-search-shouye-zero.png)；Eden [预览 0](eden/shots/e26i-20-keyboard-shouye-zero.png) → [结果 0](eden/shots/e26i-21-search-shouye-zero.png)。无可点击结果，无法打开“首页”。
- [x] `zxzdr`：Peanuts [预览 0](peanuts/shots/p26i-20-keyboard-zxzdr-zero.png) → [结果 0](peanuts/shots/p26i-21-search-zxzdr-zero.png)；Eden [预览 0](eden/shots/e26i-37-keyboard-zxzdr-zero.png) → [结果 0](eden/shots/e26i-38-search-zxzdr-zero.png)。无“珍稀种敌人”可见/可打开。
- [x] `lcgl`：Peanuts [10 条结果](peanuts/shots/p26i-12-search-lcgl.png)，Eden [10 条结果](eden/shots/e26i-29-search-lcgl.png)；隐藏“流程攻略”（ID 3362）未出现。
- [x] Peanuts `zmc`：[预览](peanuts/shots/p26i-05-keyboard-zmc.png) → [结果](peanuts/shots/p26i-06-search-zmc.png) → [捉迷藏详情](peanuts/shots/p26i-07-zhuomicang-detail.png) → [返回原结果页](peanuts/shots/p26i-08-search-zmc-back.png)。
- [x] Eden `zmc`：[预览](eden/shots/e26i-22-keyboard-zmc.png) → [结果](eden/shots/e26i-23-search-zmc.png) → [详情](eden/shots/e26i-24-detail-zmc.png) → [返回](eden/shots/e26i-25-search-zmc-back.png)。
- [x] Peanuts `lcgl`：[预览](peanuts/shots/p26i-11-keyboard-lcgl.png) → [结果](peanuts/shots/p26i-12-search-lcgl.png) → [详情](peanuts/shots/p26i-13-guide-detail.png) → [返回](peanuts/shots/p26i-14-search-lcgl-back.png)。
- [x] Eden `lcgl`：[预览](eden/shots/e26i-28-keyboard-lcgl.png) → [结果](eden/shots/e26i-29-search-lcgl.png) → [详情](eden/shots/e26i-30-guide-detail.png) → [返回](eden/shots/e26i-31-search-lcgl-back.png)。
- [x] 攻略第 2/16 页：Peanuts [第2页](peanuts/shots/p26i-16-guide-page2.png) → [详情](peanuts/shots/p26i-17-guide-page2-detail.png) → [返回仍第2页](peanuts/shots/p26i-18-guide-page2-back.png)；Eden [第2页](eden/shots/e26i-33-guide-page2.png) → [详情](eden/shots/e26i-34-guide-page2-detail.png) → [返回仍第2页](eden/shots/e26i-35-guide-page2-back.png)。
- [x] 9 组本轮 PNG 哈希对照全部通过（`zmc`、`lcgl`、第2页、清空回第1页、Eden 重导前后）：[search-return-checks.json](search-return-checks.json)。
- [x] 正常资料 421/170：Peanuts [421](peanuts/shots/p26i-29-docs-task-guide-bucket.png) / [170](peanuts/shots/p26i-30-docs-guide-170.png)；Eden [421](eden/shots/e26i-46-docs-task-guide.png) / [170](eden/shots/e26i-47-docs-guide-170.png)。

## E. 地图/弹窗/物品武器快速复核

- [x] 资料分类 → 地区 → 地图列表 → 指定地图三级点击路径成功；实际点击日志记录在两端 `actions.jsonl`。
- [x] Peanuts：[556](peanuts/shots/p26i-22-chest-556.png)、[204/213 集合](peanuts/shots/p26i-23-chest-cluster.png)、[204 完整](peanuts/shots/p26i-24-chest-204.png)、[采集点](peanuts/shots/p26i-25-collect.png)、[打捞点](peanuts/shots/p26i-26-salvage.png)、[物品](peanuts/shots/p26i-27-item-categories.png)、[武器](peanuts/shots/p26i-28-weapon-categories.png)。
- [x] Eden：[556](eden/shots/e26i-39-chest-556.png)、[204/213 集合](eden/shots/e26i-40-chest-cluster.png)、[204 完整](eden/shots/e26i-41-chest-204.png)、[采集点](eden/shots/e26i-42-collect.png)、[打捞点](eden/shots/e26i-43-salvage.png)、[物品](eden/shots/e26i-44-item-categories.png)、[武器](eden/shots/e26i-45-weapon-categories.png)。
- [x] 未执行宝箱标记写入，未打开写操作。快速复核通过。

## F. 日志、完整性与退出顺序

- [x] Peanuts 操作日志 108 条 / 32 张截图；[actions.jsonl](peanuts/actions.jsonl)、[logcat](peanuts/raw/logcat-test-tail.txt)。
- [x] Eden 操作日志 149 条 / 51 张截图；[actions.jsonl](eden/actions.jsonl)、[logcat](eden/raw/logcat-test-tail.txt)、[退出后日志](eden/raw/eden-log-tail-3000-after-exit.txt)。
- [x] Peanuts 安装后 vs 测试后：模块、资源、2 份游戏存档哈希完全一致。[安装后](peanuts/raw/metadata-baseline.txt) / [测试后](peanuts/raw/metadata-after-tests.txt)。
- [x] Eden 安装后 vs 测试后：模块、资源、persist、7 份 player/system save 哈希完全一致。[安装后](eden/raw/metadata-baseline.txt) / [测试后](eden/raw/metadata-after-tests.txt)。
- [x] Peanuts 先完成并退出：官方 `game do=stop`，随后关闭宿主，确认无 `dev.nxnative.android.peanuts` 进程；之后才启动/验收 Eden。[Peanuts 终态](peanuts/raw/32-final-state.txt)。
- [x] Eden 通过正常侧边菜单“退出模拟”回到 MainActivity：[退出菜单](eden/shots/e26i-48-exit-menu.png)、[退出后](eden/shots/e26i-49-eden-home-after-exit.png)。
- [x] 终态设备：[device-state-final.txt](raw/device-state-final.txt)；Peanuts 无进程，Eden MainActivity（PID 22611）。
- [x] 临时为防掉线设置的 `stay_on_while_plugged_in`（15）已恢复原始值 0；不外改其他后台。
- [x] Eden 第一次启动“开始→确认”后仍停留详情页；重试同一入口后进入标题/模拟（既有现象，不计失败）。[第一次确认后](eden/shots/e26i-13-title.png)、[重试对话框](eden/shots/e26i-14-start-dialog-retry.png)、[标题](eden/shots/e26i-15-title.png)、[游戏世界](eden/shots/e26i-17-game-world.png)、[辅助屏 .26](eden/shots/e26i-17-companion.png)。
- [x] 设备开始时在 Bootloader；用户手动退出后完成验收；本代理未重启/刷写掌机。

完整报告：[REPORT.md](REPORT.md)。全部证据哈希：[SHA256SUMS.txt](SHA256SUMS.txt)。
