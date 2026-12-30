# 0.01-rc · P4.17 验收候选（预发布）

> **状态：`0.01-rc` 预发布（Pre-release），不是稳定正式版。**  
> 本预发布只提供最新 P4.17 候选包；P4.15 / P4.16 回滚包不随此预发布提供，也不提交到仓库 Git。当前版本尚未达到稳定 Release 状态，因此不创建稳定 Release。

- 仓库：<https://github.com/DokiOnjouji/xb2-duo>
- 安装/回滚完整指南：<https://github.com/DokiOnjouji/xb2-duo/blob/main/INSTALL.md>
- 版本历史：<https://github.com/DokiOnjouji/xb2-duo/blob/main/CHANGELOG.md>

## 下载（0.01-rc 预发布）

| 用途 | 文件（点击下载） | 大小 | SHA-256 |
|---|---|---:|---|
| **P4.17 最新候选** | [0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip](https://github.com/DokiOnjouji/xb2-duo/releases/download/0.01-rc/0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip) | 40,055,754 B | `a8498dd631a8dc45833b058ecbaab8b493f3cf608331af3a70e8c73f5996caff` |
| 校验清单 | [SHA256SUMS.txt](https://github.com/DokiOnjouji/xb2-duo/releases/download/0.01-rc/SHA256SUMS.txt) | — | 含 P4.17 包与模块摘要 |

- 包内模块：172,984 B，SHA-256 `d2235540a808cd5dee0cbd8afb5fedc18573394a75dd6542cb6aa9e91a9b3f32`。
- 包文件为已验收候选的原始字节，未重新构建、未重新打包、未重新做设备安装。

PowerShell 校验：

```powershell
(Get-FileHash -Algorithm SHA256 -LiteralPath '0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip').Hash.ToLower()
# a8498dd631a8dc45833b058ecbaab8b493f3cf608331af3a70e8c73f5996caff
```

## 主要变化

### 宝箱五列表格与本地手动状态

- 宝箱表头固定为 **掉落物 / 数量 / 场景技能等级要求 / 出现条件 / 标记打开**（31/15/24/15/15%）。
- 每个掉落物一行；技能、出现条件、“标记打开”各为跨全部掉落行的宝箱级合并单元格，每张表只显示/交互一次。
- 每张宝箱表自带按钮：未打开显示“标记打开”，已打开显示“取消标记”；点击只切换该宝箱的本地槽位，弹窗和滚动位置保持；多宝箱弹窗中各表独立。旧底部共享手动条和上一张/下一张选择已移除。
- 手动状态只写插件本地配置（67 个 `xc2.chest.b0..b66` 持久位图，单脏块回读确认），不写游戏存档；界面固定标注“手动标记”“仅本地，非游戏真实状态”。
- 未打开为分类色箱形；已打开为低饱和半透明灰蓝 + 明确对勾；混合/部分打开的聚合点不冒充全开。

### 缩放拆分 / 重新聚合

- 聚合态使用固定 16×16 网格；`z ≥ 1.80` 拆分，拆分态仅 `z ≤ 1.70` 重新聚合（10% 滞回）。
- 拆分态按离线坐标与 `pid` 升序为每个可见点生成独立标点；重叠点有 58 图像像素最小间距的稳定显示偏移（不入持久化）。独立点命中半径 48 逻辑像素，聚合点仍用 58。
- 独立点弹窗只包含该离线点自己的条目与宝箱状态。
- 切图、切楼层、筛选切换清理旧弹窗；弹窗打开时宿主使用不启用缩放的模态表格层，关闭后再进行双指缩放；Sample 对实际缩放变化仍执行防御性清理。
- 不依赖玩家定位、运行时坐标、额外 APK、host-sim 或 WSL；没有新增缩放条或 32/64 自适应网格。

### 保持不变

- 采集点继续使用确认的 P4.15 九列网格与按类型独立表格。
- 资料页、任务/敌人/采集/打捞资料索引、`point-details.bin`、90 张底图、本地资料目录/索引/图片均未改；`.17` 与 `.16` 的 399 个成员中 393 个逐字节一致。
- 不恢复定位/跟随，不写游戏存档或游戏内存。

## 安装（只导入 dsmod 插件包）

不需要安装或替换任何 APK，不需要修改宿主；DLC 1..6、Update 3.0.1 和存档保持不动。同一时间只启用一个双屏 Companion/Add-on。

- **Peanuts QA 0.2.2.1**：将 P4.17 `.dsmod.zip` 放入设备 Download → 打开 Peanuts → `ゼノブレイド２` 详情/Companion → **Install from file** → 选择该 ZIP → 确认版本 `1.1.0-map-preview.17` → 启动游戏。若设备装有另一份同版本但不同构建的 `.17` 并提示 `Nothing changed`，先退出游戏、在 Companion 中 Remove 当前双屏项，再安装本次 `0.01-rc` ZIP。
- **Eden Duo 1.4.2**：长按游戏卡片 → **附加项** → **＋ 安装** → 选择 **Dual screen mods** → 在 DocumentsUI 选择本次 `0.01-rc` ZIP → 确认出现 `XC2DuoP4MapPreviewCompanion-1.1.0-map-preview.17` → 返回详情点 **开始** → 选择原自定义配置（保留原 content URI/分辨率）→ 进入游戏。
- 详细步骤、校验命令和故障排查见仓库 [INSTALL.md](https://github.com/DokiOnjouji/xb2-duo/blob/main/INSTALL.md)。

### 回滚（P4.16 / P4.15，不随 0.01-rc 提供）

| 目标 | 包名（保留在你原有的本地目录，不在此预发布中） | 大小 | 包 SHA-256 |
|---|---|---:|---|
| P4.16 | `0100F3400332C000-XC2JP-1.1.0-map-preview.16.dsmod.zip` | 40,052,798 B | `20972f92ee8e7acba2d26a3ea6aaa6b2c1aa0145baf48b8dd2308e154e2a3ba0` |
| P4.15 | `0100F3400332C000-XC2JP-1.1.0-map-preview.15.dsmod.zip` | 40,032,688 B | `bc3b849379d79de87d19374eccf86637b5895b8fbeb5bac13683669ed3b03659` |

- **P4.16** 模块 SHA-256：`2110cdef029b51c6e73310c95914be769e8d6743846a8eee86cdb4703996736d`。
- **P4.15** 模块 SHA-256：`070a20703446f09c086a0f14ee2298baa23169881a42ce5a7bc22f4cdcacd919`。
- 回滚步骤：Peanuts 通过 Companion **Install from file** 选已保留的目标 ZIP（必要时先 Remove 当前 `.17`）；Eden Duo 在附加项删除当前 P4.17 行后以 **Dual screen mods** 安装目标 ZIP。只切换双屏插件，不卸载 APK，不删除 DLC、Update 或存档。
- 详细步骤见仓库 [INSTALL.md 的回滚章节](https://github.com/DokiOnjouji/xb2-duo/blob/main/INSTALL.md#6-回滚到-p415-或-p416)。`0.01-rc` 只提供最新包，故 P4.15/P4.16 不提供 GitHub 下载链接，请使用此前保留的原验收件并核对上表哈希。

## 验证结果

| 检查 | 结果 |
|---|---|
| Windows Zig 0.13.0 两次独立构建 A/B | 字节一致：40,055,754 B，SHA-256 `a8498dd6…96caff`，模块 SHA-256 `d2235540…9b3f32` |
| 包结构/资源/只读边界（`tests/verify_p4.py`） | **43/43 PASS** |
| P4.17 功能/几何/清单门禁（`diagnostics/verify_p417_changes.py`） | **32/32 PASS**；1,726 个筛选 3 单元最大适配高度 672 px（≤688） |
| 宝箱键表测试（`tests/test_p4_chestmarks.py`） | **6/6 OK** |
| Peanuts QA 0.2.2.1 实机 | 标记/取消、重启保持、放大拆分、独立点点击/状态、重新聚合、再次拆分、切图/切楼层/筛选清理通过 |
| Eden Duo 1.4.2 实机 | 同一组核心验收通过；原生日志确认 `z=1.844` 拆分、`z=1.685` 重新聚合、`Restore ... b10=1048576` |
| 游戏存档 | Peanuts 两个游戏存档文件 SHA-256 前后相同；Eden 用户/系统存档文件在重启前后逐项相同 |

- 完整实现与实机报告：<https://github.com/DokiOnjouji/xb2-duo/blob/main/evidence/20261230-p417-map-features/REPORT.md>
- 人工核验清单（含未直接执行的边界项）：<https://github.com/DokiOnjouji/xb2-duo/blob/main/evidence/20261230-p417-map-features/MANUAL-CHECKLIST.md>
- 设计/数据键：<https://github.com/DokiOnjouji/xb2-duo/blob/main/docs/P417-DESIGN.md>、<https://github.com/DokiOnjouji/xb2-duo/blob/main/docs/P417-DATA-KEYS.md>

## 已知边界

- 弹窗打开时宿主显示非缩放模态表格层，双指缩放不会送达 `pan_zoom`；因此“弹窗打开同时缩放”不能通过触摸直接触发。关闭弹窗后正常缩放，代码层仍对真实缩放变化清空旧弹窗。
- 未在真机直接覆盖：同点双宝箱 `ma10a_f02|1|5532`、宿主写失败/坏键表、4× 极限性能。
- 本预发布只含最新 P4.17 包；P4.15/P4.16 回滚包不提供下载。当前版本未达到稳定 Release 状态，`0.01-rc` 不构成稳定版发布承诺。
- 包内 manifest 保留构建时的 `release_usable:false`，未重新构建修改。上游资源来自项目维护者指定的 `xc2-local`（`https://xenoblade2.cn/`）；本预发布不额外声明上游资源再分发授权。
