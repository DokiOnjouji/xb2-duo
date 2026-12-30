# P4.17 实现与实机验收报告

日期：2026-12-30（Asia/Hong_Kong）  
基线：P4.15 稳定包 `1.1.0-map-preview.15` / 保留的 P4.16 宝箱本地状态基线  
候选：`1.1.0-map-preview.17`  
状态：**Windows 两次独立构建、包完整性/几何/范围静态门禁与 Peanuts QA、Eden Duo ADB 实机验收均已完成。**

## 1. 交付身份

| 项目 | 值 |
|---|---|
| 候选路径 | `out/0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip` |
| 候选大小 | **40,055,754 B** |
| 候选 SHA-256 | **`a8498dd631a8dc45833b058ecbaab8b493f3cf608331af3a70e8c73f5996caff`** |
| ZIP 成员 | **399**（262 数据/字库 + 5 身份/模块 + 4 地图元数据/弹窗 + 90 RGBA + 3 本地资料元数据/索引 + 33 本地图 + 2 源快照） |
| 包内模块 | `0100F3400332C000.so`，**172,984 B**，SHA-256 **`d2235540a808cd5dee0cbd8afb5fedc18573394a75dd6542cb6aa9e91a9b3f32`** |
| 宝箱键表 | `map-enhancement/chest-marks.bin`，38,560 B，`df24cec80dfda3213bba887d68effb43a2169a55963ba61742a0ec6e9d4f94da`；槽位表沿用 `.16` |
| 保留 `.15` SHA-256 | `bc3b849379d79de87d19374eccf86637b5895b8fbeb5bac13683669ed3b03659`（未改） |
| 保留 `.16` SHA-256 | `20972f92ee8e7acba2d26a3ea6aaa6b2c1aa0145baf48b8dd2308e154e2a3ba0`（未改） |

构建 A、B 与正式候选字节一致，见 [dual-build.json](build/dual-build.json)、
[artifact-hashes.tsv](build/artifact-hashes.tsv)、[A 构建记录](build/repro-p417-a-build.json)、
[B 构建记录](build/repro-p417-b-build.json)。

## 2. 实现内容

### 2.1 宝箱本地手动状态

- 数据实测 **801 个宝箱点位、802 个宝箱条目、83 张含宝箱地图**；唯一同点多宝箱为
  `ma10a_f02|1|5532`。点位键为 `map_id|floor|point_id`，同点多宝箱追加 `|entry_id`。
- 永久槽位继续来自 `spec/chest-marks-v1.json` → `map-enhancement/chest-marks.bin`（magic
  `X2P4CHM1`，版本 1，槽位 0..801，2048 槽容量）；正常构建缺少/变更身份会失败，退役槽位不复用。
- 宿主本地持久化继续使用 67 个 31 位块 `xc2.chest.b0..b66`，manifest 同时列入 `flags` 与
  `persist_flags`。模块单脏块发布 `xc2.chest.pending<N>` / `xc2.chest.value`，manifest 的
  `p416_chest_apply<N>` 以 16 ms `enforce` 写宿主配置，模块回读 `@flag:...` 确认后才清 dirty。
- 不写游戏内存/存档；手动状态界面明确标注“手动标记”“仅本地，非游戏真实状态”，保存状态区分
  “保存中…”与“已保存”。已打开宝箱采用低饱和、半透明灰蓝圆点、去饱和外环与明确对勾；
  未打开保持分类色箱形；混合/部分打开聚合不显示全部打开对勾。

### 2.2 宝箱 P4.16 五列表格（本次新改）

相关实现：`native/src/xc2_p415_popup.[ch]`、`xc2_ui.c`、`xc2_p1.c`。

- 表头固定为 **掉落物 / 数量 / 场景技能等级要求 / 出现条件 / 标记打开**，列宽比例
  31% / 15% / 24% / 15% / 15%（与 `P4.16-chest-status-table-wireframe.svg` 一致）。
- 每个宝箱的每个掉落物单独一行；数量取自该掉落；技能、条件、标记打开各为一个跨全部掉落行的
  宝箱级合并单元格，**整张表只绘制一次、只交互一次**，不会在每个掉落行重复。
- 每张宝箱表在“标记打开”列内自带按钮：未打开显示“标记打开”，已打开显示“取消标记”，点击动作是
  对同一槽位取反（`chest_set_manual(s, slot, !old)`）；弹窗保持打开、滚动位置不变。
- 标题行右侧显示 `手动标记：已打开/未打开 · 已保存/保存中… · 仅本地，非游戏真实状态`；
  无效映射显示“不可用”，不伪称可保存。
- 旧的底部共享手动条、上一张/下一张选择器和 `popup_chest_idx` 运行逻辑已移除；`popup_chest_idx`
  仅作为兼容字段恒为 0。多宝箱弹窗中每张宝箱表各有独立按钮，互不串联。
- 采集点弹窗继续使用 P4.15 九列表格和按类型独立表格；本候选未改动其列宽、行结构、配色和滚动规则。

### 2.3 缩放拆分 / 聚合（本次新改）

相关实现：`native/src/xc2_app.h`、`xc2_p416_state.[ch]`、`xc2_p1.c`、`xc2_ui.c`。

- 两态滞回：聚合态 `z ≥ 1.80` 进入拆分；拆分态仅 `z ≤ 1.70` 回到聚合。`xc2_zoom_mode_next`
  在 Sample 中按当前模式执行；没有 16/32/64 自适应网格，也没有新增地图内缩放条。
- 聚合态仍为 P4.15 的固定 16×16 格：质心、15×15 基准标记、58 逻辑像素聚合命中半径保持不变。
- 拆分态调用 `xc2_independent_markers(map, view_w, filter, ...)`，只使用 `p1maps.bin` 的离线百分比坐标
  与 `pid`，按 `pid` 升序生成每个可见点一个独立标点；不读取玩家定位/运行时坐标，不访问游戏内存。
  重叠点在当前视图按固定 58 图像像素最小间距获得稳定显示偏移；偏移不入持久化、不改变离线身份。
- 独立点命中半径 48 逻辑像素，取最近者，平分按 pid；命中后弹窗以 `popup_pid` 为该离线点身份，
  标题栏与表格只包含该点条目。聚合弹窗仍用 `popup_grid=16, popup_cx/cy`。
- 弹窗打开时宿主切换到 `mapview_table` 模态层（无 `pan_zoom`），因此真实用户不能在弹窗打开时同时
  拖动/缩放地图；关闭弹窗后缩小或放大才能改变视图。代码层仍在 Sample 检测实际缩放变化与跨阈值变化，
  并清空 `popup_kind/pid/cx/cy/off/grid/chest_idx` 与 `map_pid`，作为防御性状态机。
- 切图、切楼层、筛选切换均在设备上验证了旧弹窗清理；图/提示图内容寻址键包含 cluster mode、
  popup 身份、67 块手动位图和保存状态。

## 3. 自动验证

### 3.1 构建与包完整性

- 两次独立 Windows Zig 0.13.0 构建 A/B（无 WSL、无 host-sim）：
  40,055,754 B，候选 SHA-256 均为 `a8498dd6…96caff`；模块 SHA-256 均为 `d2235540…9b3f32`。
- `tests/verify_p4.py`：**43/43 PASS**（[p4-verify.json](build/p4-verify.json)、[原始输出](build/verify-p4.txt)）。
- 与 `.16` 候选比较：399 成员无增删，仅 6 个模块/版本身份成员变化（`.so`、`package.json`、
  `dualscreen/manifest.json`、`dualscreen/README.txt`、`A1B349C65F6EC42D.json`、
  `map-enhancement/manifest.json`）；其余 **393** 个成员逐字节一致，含 90 张底图、`point-details.bin`、
  `chest-marks.bin`、262 个继承数据/字库和 90 张本地资料图/索引。
- `P3` 的正式包、rc1 包与正式模块哈希、`.15`/`.16` 候选均未变（`verify_p4.py` 实测）。

### 3.2 P4.17 功能/几何门禁

- `diagnostics/verify_p417_changes.py` 对最终候选 **32/32 PASS**
  （[p417-static-gate.json](build/p417-static-gate.json)、[原始输出](build/verify-p417-static.txt)）。
- 其中复核：五列表头与列宽、宝箱级合并单元格各绘制一次、每掉落一行、每表独立按钮、旧共享底栏移除、
  无 32/64 网格/缩放条、两态阈值与滞回、独立标点仅用离线坐标/稳定 pid/58 px 偏移、渲染与命中同源、
  点位/楼层/筛选/缩放清理、67 个 flag/persist/action/enforce 输出。
- 几何重算覆盖全部 **1,726** 个筛选 3 单元：最大适配高度 **672 px**、最紧档最大 **542 px**，全部
  ≤ 688 px，无滚动兜底触发；一宝箱 6 个掉落时六行均在一屏内。
- `tests/test_p4_chestmarks.py`：**6/6 OK**（[chestmarks-tests.txt](build/chestmarks-tests.txt)）。

## 4. 真机验收

设备：**Retroid Pocket Duo Lite Plus，序列 `8707947a`，Android 16**。  
用户为恢复 ADB 按下掌机电源后重新开启 USB 调试；本会话此后**没有再重启掌机**。为持久化验证只重启了
Peanuts 游戏会话与 Eden 宿主应用。设备内存充足，未触发清理后台的步骤。整个验收未使用 WSL 或 host-sim。

### 4.1 Peanuts QA 0.2.2.1

- 最终 `.17` 通过正常 Peanuts companion 安装路径写入；安装前发现设备已有另一份同版本但模块哈希不同的
  旧 `.17` 开发包（Peanuts 对同版本返回 `Nothing changed`），因此先移除该旧 companion 包再安装本次
  候选。最终 `installed.json` 为 `1.1.0-map-preview.17`，活动模块 SHA-256 为
  `d2235540a808cd5dee0cbd8afb5fedc18573394a75dd6542cb6aa9e91a9b3f32`（见
  [peanuts/raw/installed-after.json](peanuts/raw/installed-after.json)、
  [peanuts/raw/installed-final.json](peanuts/raw/installed-final.json)）。
- 操作与结果：

| 验收项 | 观察 | 截图 |
|---|---|---|
| 宝箱五列表格 | 宝箱 205 标题为“宝箱 205 地点：格尔特蒙特 地区：阿伐利缇亚商会”；两行掉落（线圈晶片×1、普通核心水晶×2）；技能/条件/标记打开各只在合并列出现一次；“标记打开”按钮独占该列 | [02-chest-popup.png](peanuts/shots/02-chest-popup.png) |
| 标记打开 | 点击后弹窗保持打开，按钮变“取消标记”，状态行变“已打开 · 已保存”，地图对应标的变灰蓝半透明+对勾 | [03-chest-opened-popup.png](peanuts/shots/03-chest-opened-popup.png)、[04-map-after-mark.png](peanuts/shots/04-map-after-mark.png) |
| 取消/恢复未打开 | 重新打开后点“取消标记”，按钮恢复“标记打开”，状态回“未打开 · 已保存”；persist 对应块归零 | [05-chest-reopen-opened.png](peanuts/shots/05-chest-reopen-opened.png)、[06-chest-unmarked-popup.png](peanuts/shots/06-chest-unmarked-popup.png)、[persist-after-unmark.json](peanuts/raw/persist-after-unmark.json) |
| 重启保持 | 再次标记后关闭弹窗，Peanuts 正常停止并重启游戏会话（不重启设备）；重启地图仍显示已打开对勾；persist 前后相同（67 flags，`b10=1048576`）；存档哈希相同 | [08-map-marked-before-restart.png](peanuts/shots/08-map-marked-before-restart.png)、[09-after-host-restart.png](peanuts/shots/09-after-host-restart.png)、[persist-before-restart.json](peanuts/raw/persist-before-restart.json)、[persist-after-restart.json](peanuts/raw/persist-after-restart.json)、[saves-before.txt](peanuts/raw/saves-before.txt)、[saves-after.txt](peanuts/raw/saves-after.txt) |
| 放大拆分 | 双指外扩后由 16×16 群组变为多个独立标点（1450 物理屏上的约 3× 地图；“聚合 2”气泡消失） | [10-pinch-out-split.png](peanuts/shots/10-pinch-out-split.png) |
| 独立点弹窗 | 点独立标点只显示宝箱 213（不是 205，也不是同格的 204）；技能/条件/按钮只属 213 | [11-independent-popup.png](peanuts/shots/11-independent-popup.png) |
| 独立状态 | 标记 213 后，拆分地图出现两个灰蓝对勾（205、213）；persist `b10` 从 1048576 变 3145728（bit20+bit21） | [12-independent-213-marked-popup.png](peanuts/shots/12-independent-213-marked-popup.png)、[13-split-two-open.png](peanuts/shots/13-split-two-open.png)、[persist-after-independent-mark.json](peanuts/raw/persist-after-independent-mark.json) |
| 重新聚合 | 双指内捏回约 1.0× 后恢复 16×16 群组；含 204/213 的“2”群组仍为普通聚合色，不冒充全开；打开聚合弹窗可见 204 未打开、213 已打开且各表独立 | [14-pinch-in-reaggregated.png](peanuts/shots/14-pinch-in-reaggregated.png)、[15-cluster-popup-partial-open.png](peanuts/shots/15-cluster-popup-partial-open.png) |
| 再次拆分 | 关闭聚合弹窗后再次放大，205/213 两个独立点的已打开状态仍保持 | [17-resplit-two-open.png](peanuts/shots/17-resplit-two-open.png) |
| 筛选清理 | 独立点弹窗打开时点“全部”，旧弹窗关闭并显示当前过滤标点；切回“采集/宝箱”正常 | [18-split-popup-before-filter.png](peanuts/shots/18-split-popup-before-filter.png)、[19-filter-switch-clears-popup.png](peanuts/shots/19-filter-switch-clears-popup.png)、[20-filter-back-collect.png](peanuts/shots/20-filter-back-collect.png) |
| 切图清理 | 独立点弹窗打开时点地图选择，进入手选地区页且无旧弹窗；选古拉后回到默认聚合态 | [21-popup-before-map-switch.png](peanuts/shots/21-popup-before-map-switch.png)、[22-map-picker-clears-popup.png](peanuts/shots/22-map-picker-clears-popup.png)、[23-gormott-new-map.png](peanuts/shots/23-gormott-new-map.png) |
| 切楼层清理 | 古拉托里格镇打开宝箱 528 弹窗后点楼层选择，进入楼层页无旧弹窗；选第 2 层回到聚合态 | [24-gormott-popup.png](peanuts/shots/24-gormott-popup.png)、[25-floor-picker-clears-popup.png](peanuts/shots/25-floor-picker-clears-popup.png)、[26-floor-switched.png](peanuts/shots/26-floor-switched.png) |

Peanuts 最终 persist 为 67 flags、`xc2.chest.b10=3145728`（[persist-final.json](peanuts/raw/persist-final.json)）；
`saves-before.txt` 与 `saves-after.txt` 的两个游戏存档 SHA-256 完全一致。测试期间重启前后 persist 的
相等性亦已实测。Peanuts 宿主原始日志保存在
[peanuts/raw/host-0100F3400332C000-20261230-161203.log](peanuts/raw/host-0100F3400332C000-20261230-161203.log)
与 [peanuts/raw/host-0100F3400332C000-20261230-160908.log](peanuts/raw/host-0100F3400332C000-20261230-160908.log)；
Peanuts 宿主日志未包含 DSMod 的 INFO 行（模块改走 host log 后的输出在该宿主日志中不可见），因此
Peanuts 的保存证据以 persist JSON 与设备截图为准，Eden 侧则同时有完整模块日志。

### 4.2 Eden Duo 1.4.2

- 通过 Eden 正常 Add-ons UI：游戏卡片长按 → 附加项 → 安装 → `Dual screen mods` → 系统文件选择器选择
  `/sdcard/Download/0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip`（设备端 SHA-256 与候选相同）。
  导入步骤截图：[01-details.png](eden/shots/01-details.png)、[02-addons.png](eden/shots/02-addons.png)、
  [03-install-type-dialog.png](eden/shots/03-install-type-dialog.png)、[04-file-picker.png](eden/shots/04-file-picker.png)、
  [09-after-pick-14s.png](eden/shots/09-after-pick-14s.png)。导入后 load 目录仅含 `.17`，**399 文件**，模块
  SHA-256 与候选相同（[load-verify.txt](eden/raw/load-verify.txt)）。
- 游戏正常启动到 `EmulationActivity`，辅助屏显示 `v1.1.0-map-preview.17`（[12-aux-start-8s.png](eden/shots/12-aux-start-8s.png)）。
- 操作与结果：

| 验收项 | 观察 | 截图/日志 |
|---|---|---|
| 五列表格 | 宝箱 205 弹窗与 Peanuts 同样的五列表格、合并技能/条件/按钮与独立状态文字 | [eden-01-chest-popup.png](eden/shots/eden-01-chest-popup.png) |
| 标记/取消 | 点击“标记打开”→“取消标记”；关闭后对应地图标点灰蓝对勾；重新打开后取消，按钮恢复“标记打开”，地图恢复箱形 | [eden-02-chest-marked-popup.png](eden/shots/eden-02-chest-marked-popup.png)、[eden-03-map-marked.png](eden/shots/eden-03-map-marked.png)、[eden-05-cancelled-popup.png](eden/shots/eden-05-cancelled-popup.png)、[eden-06-map-unmarked.png](eden/shots/eden-06-map-unmarked.png) |
| 重启保持 | 再标记后重启 Eden 宿主应用（`am force-stop` 后正常主界面重新开始游戏；不重启设备），地图仍显示宝箱 205 的灰蓝对勾。完整 Eden 日志确认启动时 `Restore: flag 'xc2.chest.b10' = 1048576`，首帧 `chest config loaded ... open=1` | [eden-08-map-marked-before-restart.png](eden/shots/eden-08-map-marked-before-restart.png)、[eden-09-relaunch-main.png](eden/shots/eden-09-relaunch-main.png)、[eden-10-relaunch-details.png](eden/shots/eden-10-relaunch-details.png)、[eden-11-load-config-dialog.png](eden/shots/eden-11-load-config-dialog.png)、[eden-12-after-restart-marked.png](eden/shots/eden-12-after-restart-marked.png)、[p4-module-log.txt](eden/raw/p4-module-log.txt) |
| 放大拆分 | Peanuts 同款双指手势后出现独立标点；日志 `P4.17 zoom recompute mode=split zoom_x1000=1844 recomputes=1` | [eden-13-split.png](eden/shots/eden-13-split.png) |
| 独立点弹窗/点击/状态 | 点独立宝箱 213，弹窗只显示其自己的条目（`P4.17 popup open mode=split grid=independent pid=23`）；标记后 205、213 两个点各有对勾；日志 `chest manual key=ma02a_f01|0|23 entry=11634 open=1 slot=331 chunk=10 bit=21`，随后 `chest saved chunk=10 value=3145728 scope=host-local-config` | [eden-14-independent-popup.png](eden/shots/eden-14-independent-popup.png)、[eden-15-independent-213-marked-popup.png](eden/shots/eden-15-independent-213-marked-popup.png)、[eden-16-split-two-open.png](eden/shots/eden-16-split-two-open.png)、[p4-module-log.txt](eden/raw/p4-module-log.txt) |
| 重新聚合 | 内捏后恢复 16×16 聚合；日志 `P4.17 zoom recompute mode=cluster zoom_x1000=1685 recomputes=2`；聚合弹窗显示 204 未打开、213 已打开且独立按钮 | [eden-17-reaggregated.png](eden/shots/eden-17-reaggregated.png)、[eden-18-cluster-popup-partial.png](eden/shots/eden-18-cluster-popup-partial.png)、[p4-module-log.txt](eden/raw/p4-module-log.txt) |
| 再次拆分 | 再次外扩后两个独立点的已打开状态仍在 | [eden-19-resplit.png](eden/shots/eden-19-resplit.png) |
| 筛选清理 | 打开独立点弹窗后切换“全部”，旧弹窗关闭，截图只显示地图当前过滤的标点 | [eden-20-popup-before-filter.png](eden/shots/eden-20-popup-before-filter.png)、[eden-21-filter-cleared-popup.png](eden/shots/eden-21-filter-cleared-popup.png) |
| 切图清理 | 独立点弹窗打开时点地图选择，进入选图页且无旧弹窗 | [eden-23-popup-before-map-picker.png](eden/shots/eden-23-popup-before-map-picker.png)、[eden-24-map-picker-clears-popup.png](eden/shots/eden-24-map-picker-clears-popup.png)、[eden-25-return-map.png](eden/shots/eden-25-return-map.png) |

Eden 用户/系统存档文件 SHA-256 在宿主重启前后及本轮验收结束时逐项一致
（[saves-before-host-restart.txt](eden/raw/saves-before-host-restart.txt) 与
[saves-after.txt](eden/raw/saves-after.txt)）。Eden 完整原始日志约 100 MB，已压缩为
[eden_log.txt.gz](eden/raw/eden_log.txt.gz)（约 4.3 MB）；提取出的全部 P4.17/P4.16 诊断行见
[p4-module-log.txt](eden/raw/p4-module-log.txt)。Eden 的 UI 动作日志为 [actions.jsonl](eden/actions.jsonl)。
Eden 的 host-local persist 文件位于该宿主内部数据目录（非 debuggable 宿主，无法用 shell 直接读取）；
重启后模块日志的 `Restore` 与 `open=1` 行、以及重启后截图共同证明本地配置读回成功。

### 4.3 设备测试的已知限制

- 弹窗打开时，宿主使用 `mapview_table` 模态层而不启用 `pan_zoom`；Peanuts 上尝试在弹窗中心与弹窗上方
  未遮挡地图区双指缩放，视图均不变化（[16-modal-popup-blocks-pinch.png](peanuts/shots/16-modal-popup-blocks-pinch.png)）。
  因此“弹窗打开同时缩放并清旧弹窗”的交互路径无法在真机上直接触发；实际缩放只能在弹窗关闭时发生，
  而模块 Sample 仍包含“观察到实际缩放变化就清空弹窗”的防御逻辑，并由静态门禁覆盖。
- 本次没有在真机上覆盖同一离线点的两只宝箱 `ma10a_f02|1|5532`；键表中 802 条目的独立槽位、唯一双宝箱点
  和独立按钮切换逻辑由数据/键表门禁与 `.16` 基线测试覆盖。
- 宿主写失败、损坏键表、4x 最大倍率下的极限性能未在本轮设备时间窗内构造；不声称这些场景已通过。

## 5. 证据索引与复现

- 候选与哈希：`out/0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip`、`out/SHA256SUMS`。
- 构建：`build-release/repro-p417-final-a/`、`build-release/repro-p417-final-b/`；
  [dual-build.json](build/dual-build.json)、[artifact-hashes.tsv](build/artifact-hashes.tsv)。
- 静态/包门禁：[p4-verify.json](build/p4-verify.json)、[p417-static-gate.json](build/p417-static-gate.json)、
  [chestmarks-tests.txt](build/chestmarks-tests.txt)、[verify-p4.txt](build/verify-p4.txt)、
  [verify-p417-static.txt](build/verify-p417-static.txt)。
- Peanuts：`peanuts/shots/`（28 张有效 PNG，含重复稳定的重启后帧）、`peanuts/raw/`（persist 基线/最终/前后、saves、
  ctl results、安装状态、两份宿主原始日志）。
- Eden：`eden/shots/`（有效 PNG；含导入步骤与验收步骤）、`eden/raw/`（完整原始日志压缩包、提取日志、加载验证、
  saves、动作相关结果）、`eden/actions.jsonl`。
- 设计/数据键：[P417-DESIGN.md](../../docs/P417-DESIGN.md)、[P417-DATA-KEYS.md](../../docs/P417-DATA-KEYS.md)、
  [MANUAL-CHECKLIST.md](MANUAL-CHECKLIST.md)。
- 复现命令（PowerShell）：

```powershell
$py = 'C:\Users\toki\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe'
& $py tools\build_windows.py --build-dir build-release\repro-p417-final-a --publish
& $py tools\build_windows.py --build-dir build-release\repro-p417-final-b
& $py tests\verify_p4.py evidence\20261230-p417-map-features\build\p4-verify.json
& $py diagnostics\verify_p417_changes.py --zip out\0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip --out evidence\20261230-p417-map-features\build\p417-static-gate.json
& $py tests\test_p4_chestmarks.py
```
