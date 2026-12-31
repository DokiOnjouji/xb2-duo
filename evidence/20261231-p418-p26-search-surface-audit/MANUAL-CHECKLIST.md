# P4.18.26 搜索 hidden 过滤收口 · 人工核验清单

日期：2026-12-31（Asia/Hong_Kong）  
设备：`8707947a`（Retroid Pocket Duo Lite Plus，Android 16）  
宿主：正式 Peanuts 0.2.3（versionCode 200300）→ Eden Duo 1.4.2（versionCode 34585356）  
候选：`0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip`，40,109,810 B，SHA-256 `07088f96…860fa11`。

逐项结论：**PASS；无 FAIL 项。** 本轮未使用 host-sim/WSL，未重启掌机；ADB 串行执行；未清理与本轮无关的后台。

## A. 构建与静态门禁

- [x] 源码审计覆盖资料首页搜索、搜索全库、本体/伊拉切换、攻略分类、键盘预览、分页/滑动、返回与详情入口。
- [x] 先写后修：加强门禁在修改产品代码前为 **22/24**，失败于“共享谓词未导出”和“`open_detail()` 无可见性兜底”；101 条数据断言与分页模型当时通过。[test-first 证据](preimplementation-verify.json)。
- [x] 共享可见性谓词同时用于 `xm_search_page()`、`open_detail()` 和 `open_detail_from_map()`，且详情拒绝发生在状态变更之前。
- [x] 两次独立 Windows 构建 A/B 的候选 ZIP 逐字节一致、模块逐字节一致，均为 **400 个 ZIP 成员**。
- [x] 静态门禁：`verify_p4.py` **44/44**；`verify_p418_changes.py` **38/38**；`verify_p418_search_filter.py` **25/25**。
- [x] `build/dual-build.json`、`build/source-delta.json`、`build/artifact-hashes.tsv` 与 A/B 的 build/compile/repack 日志已固化。
- [x] 未改 `doc-index.bin` / `salvage-tables.bin` 内容：分别保持 `a6b4c985…703aeb` / `22fc9f8d…b85230`。

## B. 安装与身份

- [x] `.26` ZIP 已 `adb push` 到 `/sdcard/Download/`，设备端 SHA-256 与候选一致：`07088f96…860fa11`。[Peanuts 传输日志](peanuts/raw/01-push-and-sha.txt)。
- [x] Peanuts 通过正式包自带 `dev.peanuts.ctl.Command` 的 `cmd=companion do=install` 升级 `.25→.26`；`installed.json` 为 `.26`，活动模块 SHA-256 `36ae0d8b…0331cf` 与候选一致。[安装响应](peanuts/raw/02-install-ctl.txt)、[安装后状态](peanuts/raw/03-installed-after-foreground.txt)、[模块/资源基线](peanuts/raw/metadata-baseline.txt)。
- [x] Eden 通过正常 UI：主界面长按游戏卡 → 游戏详情 → 附加项 → 安装 → `Dual screen mods` → DocumentsUI 搜索 `map-preview.26` → 唯一 ZIP 卡片 → 导入。[导入前 .25](eden/shots/re26-02-addons-before.png) → [类型选择](eden/shots/re26-03-install-type-dialog.png) → [选择 Dual screen mods](eden/shots/re26-04-dual-screen-selected.png) → [搜索结果](eden/shots/re26-08-picker-results-26.png) → [导入后 .26](eden/shots/re26-10-addons-after-import.png)。
- [x] Eden `files/load/0100F3400332C000/` 仅含 `XC2DuoP4MapPreviewCompanion-1.1.0-map-preview.26`；活动模块 SHA-256 `36ae0d8b…0331cf`，与候选一致。[基线](eden/raw/metadata-baseline.txt)。
- [x] 两端实机界面/副屏标题均显示 `v1.1.0-map-preview.26`。

## C. 101 条 hidden 与搜索入口

- [x] 规则 `xc2-local/guide-catalog.json`：本体 hidden **93** + 伊拉 hidden **8** = **101**；[101 条 ID/名称清单](hidden-rule-101.tsv) 为 101 行。
- [x] 101 条逐项断言全部通过：每条都在原始 P1、均不在可见 `doc-index`、名称查询原始命中、过滤后不含该 ID、过滤后 hidden 命中 0。[逐条结果](verify-p418-search-filter.json) 的 `per_hidden_assertions` 为 **101/101**。
- [x] P1 原始 8,934、可见 `doc-index` 8,833；差集恰好 101，无可见资料丢失。
- [x] 分页完整遍历：本体全库 7,879/788 页、伊拉全库 954/96 页、本体攻略 155/16 页、伊拉攻略 31/4 页；每页无 hidden，页集合完整/互斥/有序。
- [x] Peanuts 资料首页→[搜索全库 7879 条 · 第 1/788 页](peanuts/shots/r26-02-search-all-empty.png)，首行“冰包心菜契约书”；Eden 同为 [7879 条/788 页](eden/shots/re26-18-search-all-empty.png)。
- [x] 两端攻略分类：本体 [Peanuts 155](peanuts/shots/r26-10-search-guide-group.png) / [Eden 155](eden/shots/re26-26-search-guide-group.png)；伊拉 [Peanuts 31](peanuts/shots/r26-19-torna-guide-group.png) / [Eden 31](eden/shots/re26-35-torna-guide-group.png)。
- [x] 键盘预览与分组计数统一走 `xm_search_page()`；在界面实测 `shouye`、`zxzdr` 均为 0。

## D. 重点 hidden

- [x] 来源 ID 1“首页”：
  - Peanuts：[`shouye` 预览 0](peanuts/shots/r26-03-keyboard-shouye-zero.png) → [结果 0，无可点击行](peanuts/shots/r26-04-search-shouye-zero.png)。
  - Eden：[`shouye` 预览 0](eden/shots/re26-19-keyboard-shouye-zero.png) → [结果 0，无可点击行](eden/shots/re26-20-search-shouye-zero.png)。
- [x] 伊拉 hidden ID 4194“珍稀种敌人”：
  - Peanuts：[`zxzdr` 预览 0](peanuts/shots/r26-20-keyboard-zxzdr-zero.png) → [结果 0](peanuts/shots/r26-21-search-zxzdr-zero.png)。
  - Eden：[`zxzdr` 预览 0](eden/shots/re26-36-keyboard-zxzdr-zero.png) → [结果 0](eden/shots/re26-37-search-zxzdr-zero.png)。
- [x] 隐藏 ID 3362“流程攻略”未出现在 `lcgl` 结果中；10 条结果均为可见章节。

## E. 正常可见资料：搜索、打开详情、返回与页码

- [x] Peanuts `zmc`：[键盘](peanuts/shots/r26-05-keyboard-zmc.png) → [结果 1 条](peanuts/shots/r26-06-search-zmc.png) → [捉迷藏详情](peanuts/shots/r26-07-zhuomicang-detail.png) → [返回原结果页](peanuts/shots/r26-08-search-zmc-back.png)。结果/返回 PNG SHA-256 相同。
- [x] Eden `zmc`：[键盘](eden/shots/re26-21-keyboard-zmc.png) → [结果 1 条](eden/shots/re26-22-search-zmc.png) → [详情](eden/shots/re26-23-zhuomicang-detail.png) → [返回](eden/shots/re26-24-search-zmc-back.png)。PNG SHA-256 相同。
- [x] Peanuts `lcgl`：[键盘 10 条](peanuts/shots/r26-11-keyboard-lcgl.png) → [结果 10 条](peanuts/shots/r26-12-search-lcgl.png) → [可见章节详情](peanuts/shots/r26-13-guide-detail.png) → [返回](peanuts/shots/r26-14-search-lcgl-back.png)。PNG SHA-256 相同。
- [x] Eden `lcgl`：[键盘 10 条](eden/shots/re26-27-keyboard-lcgl.png) → [结果 10 条](eden/shots/re26-28-search-lcgl.png) → [详情](eden/shots/re26-29-guide-detail.png) → [返回](eden/shots/re26-30-search-lcgl-back.png)。PNG SHA-256 相同。
- [x] 攻略分类第 2/16 页：Peanuts [第2页](peanuts/shots/r26-16-guide-group-page2.png) → [详情](peanuts/shots/r26-17-guide-page2-detail.png) → [返回第2页](peanuts/shots/r26-18-guide-page2-back.png)；Eden [第2页](eden/shots/re26-32-guide-group-page2.png) → [详情](eden/shots/re26-33-guide-page2-detail.png) → [返回第2页](eden/shots/re26-34-guide-page2-back.png)。两端返回截图与对应第2页 PNG SHA-256 均相同。
- [x] 8 组“结果页/详情返回”截图 SHA-256 对照全部相等：[search-return-checks.json](search-return-checks.json)。
- [x] 正常资料侧 421/170 仍可进入：Peanuts [421](peanuts/shots/r26-29-docs-task-guide-bucket.png) / [170](peanuts/shots/r26-30-docs-guide-170-list.png)；Eden [421](eden/shots/re26-45-docs-task-guide-bucket.png) / [170](eden/shots/re26-46-docs-guide-170-list.png)。

## F. 地图、弹窗、物品/武器入口快速复核

- [x] 两次本机快速复核均通过地图三级导航、宝箱 556、204/213 集合列表、204 完整弹窗、采集点完整表、打捞点完整表、物品/武器分类入口；未执行标记写入。
- [x] Peanuts：[556](peanuts/shots/r26-22-chest-556-full.png)、[集合](peanuts/shots/r26-23-chest-cluster-list.png)、[204](peanuts/shots/r26-24-chest-204-full.png)、[采集点](peanuts/shots/r26-25-collect-full.png)、[打捞点](peanuts/shots/r26-26-salvage-full.png)、[物品](peanuts/shots/r26-27-item-categories.png)、[武器](peanuts/shots/r26-28-weapon-categories.png)。
- [x] Eden：[556](eden/shots/re26-38-chest-556-full.png)、[集合](eden/shots/re26-39-chest-cluster-list.png)、[204](eden/shots/re26-40-chest-204-full.png)、[采集点](eden/shots/re26-41-collect-full.png)、[打捞点](eden/shots/re26-42-salvage-full.png)、[物品](eden/shots/re26-43-item-categories.png)、[武器](eden/shots/re26-44-weapon-categories.png)。
- [x] 未改动地图核心、宝箱标记逻辑、分类入口实现或冻结地图资源；项目内既有冻结/结构门禁全部通过。

## G. 日志、存档与最终状态

- [x] Peanuts 操作日志 **108** 条（32 张截图）；Eden 操作日志 **146** 条（50 张截图，含 11 个导入步骤）。
- [x] 原始日志：[Peanuts logcat](peanuts/raw/logcat-test-tail.txt)；[Eden logcat](eden/raw/logcat-test-tail.txt)；[Eden 退出后日志](eden/raw/eden-log-tail-3000-after-exit.txt)。
- [x] Peanuts 安装后与测试后模块/资源/2 份游戏存档哈希全部相同。
- [x] Eden 安装后与测试后模块/资源/persist/7 份系统与用户存档哈希全部相同。
- [x] Peanuts 先完成：官方 `game do=stop` 停止游戏，再关闭宿主，确认无 `dev.nxnative.android.peanuts` 进程；[最终状态](peanuts/raw/32-final-state.txt)。
- [x] 随后才启动并导入 Eden；Eden 通过侧边栏“退出模拟”返回 MainActivity；[最终设备状态](raw/device-state-final.txt)。
- [x] 终态后未再操作设备；设备未重启。

总体证据清单及哈希：[SHA256SUMS.txt](SHA256SUMS.txt)。
