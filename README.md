# XC2-Duo P4 · 1.1.0-map-preview.17

面向 Xenoblade Chronicles 2 日版的离线双屏地图预览 Companion 插件，通过 `.dsmod.zip` 为 Peanuts QA 与 Eden Duo 提供双屏地图、本地宝箱状态和缩放拆分标点。

- GitHub 仓库：<https://github.com/DokiOnjouji/xb2-duo>
- 当前预发布：<https://github.com/DokiOnjouji/xb2-duo/releases/tag/0.01-rc>（`0.01-rc`，仅提供最新 P4.17 候选包；不是稳定版 GitHub Release）
- 安装、校验、卸载与回滚：[INSTALL.md](INSTALL.md)
- P4.17 更新内容、兼容性与发布说明：[RELEASE-PAGE.md](RELEASE-PAGE.md)
- 按版本变更索引：[CHANGELOG.md](CHANGELOG.md)
- 实现与双端实机报告：[REPORT.md](evidence/20261230-p417-map-features/REPORT.md)
- 人工核验清单：[MANUAL-CHECKLIST.md](evidence/20261230-p417-map-features/MANUAL-CHECKLIST.md)

> **范围：** 本仓库保存源码、设计、验收报告与证据，**不提交 `.dsmod.zip` 包或 `.so` 模块**。当前 `0.01-rc` 预发布只提供最新 P4.17 候选包，旧包不随此预发布发布。包内 manifest 保留构建时的 `release_usable:false`；上游资源授权说明见 [RELEASE-PAGE.md](RELEASE-PAGE.md#发布说明)。

## 当前已实现功能

- **离线双屏地图：** 在宿主副屏浏览 90 张离线地图、本地资料与索引、筛选结果和独立弹窗，不依赖玩家定位或运行时坐标。
- **地图标点筛选与弹窗：** 按版本、地区、楼层和分类筛选地图标点，打开单点/分组弹窗查看掉落、采集或点位资料；宝箱使用五列表格，采集点使用九列网格。
- **宝箱本地状态：** 按离线宝箱条目维护本地“已打开/未打开”状态；手动标记只写插件本地配置，不是游戏真实开箱状态，也不写游戏存档。
- **缩放拆分标点：** 缩小时按网格聚合近邻标点；放大到阈值后按离线坐标拆为独立标点，拥有自己的命中、弹窗和宝箱状态，缩回后重新聚合。
- **宿主边界：** 只导入 `.dsmod.zip`，不需要安装或替换宿主 APK，不修改宿主 ABI、游戏存档或游戏内容；不恢复定位/跟随。

P4.17 的具体交互参数、移除项、兼容范围和验证结果集中在 [RELEASE-PAGE.md](RELEASE-PAGE.md)；完整安装、退出和回滚步骤见 [INSTALL.md](INSTALL.md)。

## 后续计划

以下为规划方向，**尚未交付，不承诺版本或时间**，也不改变当前 P4.17 已验收范围；其中资料页相关优化尚未进入当前版本。

- **资料页后续优化：** 任务条目分页/搜索；敌人按地区与普通/珍稀分类分页；采集与打捞搜索、按地区或地图导航及地图高亮；物品/武器大类入口与分页；商店按地区分类与完整商品页；以及“花的零件”独立分页。
- **多点位列表弹窗：** 在现有单点/分组弹窗基础上，规划资料页搜索高亮、地图标点筛选与多点位列表的状态隔离与后续交互。
- **现有能力后续完善：** 在不写游戏存档、不依赖玩家定位/运行时坐标/额外 APK 的前提下，继续完善地图标点筛选与弹窗、宝箱本地状态、缩放拆分的边界场景和可用性。

## 当前使用入口

当前候选版本为 **P4.17 / `1.1.0-map-preview.17`**，通过 `0.01-rc` 预发布提供。适用游戏与宿主、已知边界以及完整发布状态见 [兼容性](RELEASE-PAGE.md#兼容性) 和 [发布说明](RELEASE-PAGE.md#发布说明)。

- 只导入 `.dsmod.zip` 插件包；**不要安装/替换 APK、不要修改宿主 ABI 或游戏存档**。保留 DLC 1..6、Update 3.0.1 与原存档，同一时间只启用一个双屏插件。
- **Peanuts QA：** 在游戏 `ゼノブレイド２` 的详情/Companion 中选择 **Install from file** 并选中当前 ZIP。若同版本旧构建提示 `Nothing changed`，先 Remove 当前双屏项再安装。
- **Eden Duo：** 长按游戏卡 → **附加项** → **＋ 安装** → **Dual screen mods** → 选中当前 ZIP → 确认出现 `XC2DuoP4MapPreviewCompanion-1.1.0-map-preview.17` → 返回详情点 **开始**并保留原有自定义配置。
- 安装前置状态、完整步骤、退出与故障排查：[INSTALL.md](INSTALL.md)。

## 当前候选与必要校验

| 文件 | 包大小 | 候选包 SHA-256 | 包内模块大小 | 包内模块 SHA-256 |
|---|---:|---|---:|---|
| [0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip](https://github.com/DokiOnjouji/xb2-duo/releases/download/0.01-rc/0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip) | 40,055,754 B | `a8498dd631a8dc45833b058ecbaab8b493f3cf608331af3a70e8c73f5996caff` | 172,984 B | `d2235540a808cd5dee0cbd8afb5fedc18573394a75dd6542cb6aa9e91a9b3f32` |

- 校验清单：[SHA256SUMS.txt](SHA256SUMS.txt)（也随 `0.01-rc` 预发布提供）。
- `0.01-rc` 为 **预发布（pre-release）**，只提供上述最新 P4.17 包；该 ZIP 保持原验收字节，未重新构建或重新打包。

PowerShell 校验示例：

```powershell
$f = '0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip'
(Get-FileHash -Algorithm SHA256 -LiteralPath $f).Hash.ToLower()
# a8498dd631a8dc45833b058ecbaab8b493f3cf608331af3a70e8c73f5996caff
```

包内模块校验（只读 ZIP）：

```powershell
$zip = '0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip'
$z = [IO.Compression.ZipFile]::OpenRead((Resolve-Path $zip))
try {
  $e = $z.GetEntry('dualscreen/modules/android-arm64-v8a/0100F3400332C000.so')
  $s = $e.Open()
  try { $h = [Security.Cryptography.SHA256]::Create().ComputeHash($s) } finally { $s.Dispose() }
  [Convert]::ToHexString($h).ToLower()
  # d2235540a808cd5dee0cbd8afb5fedc18573394a75dd6542cb6aa9e91a9b3f32
} finally { $z.Dispose() }
```

## 回滚摘要

| 目标 | 包名 | 大小 | 包 SHA-256 | 模块大小 | 模块 SHA-256 |
|---|---|---:|---|---:|---|
| P4.16（仅宝箱手动状态，旧宝箱九列表格） | `0100F3400332C000-XC2JP-1.1.0-map-preview.16.dsmod.zip` | 40,052,798 B | `20972f92ee8e7acba2d26a3ea6aaa6b2c1aa0145baf48b8dd2308e154e2a3ba0` | 168,672 B | `2110cdef029b51c6e73310c95914be769e8d6743846a8eee86cdb4703996736d` |
| P4.15（九列表格稳定基线，不含 .16/.17 功能） | `0100F3400332C000-XC2JP-1.1.0-map-preview.15.dsmod.zip` | 40,032,688 B | `bc3b849379d79de87d19374eccf86637b5895b8fbeb5bac13683669ed3b03659` | 158,728 B | `070a20703446f09c086a0f14ee2298baa23169881a42ce5a7bc22f4cdcacd919` |

两个回滚包不随 `0.01-rc` 预发布提供，也不存在于本仓库 Git 中；请使用此前保留的原验收 ZIP，并按上表大小与哈希核对。Peanuts 通过 Companion 的 Install from file（必要时先 Remove 当前 `.17`）；Eden Duo 在附加项删除当前 P4.17 项后，以 **Dual screen mods** 安装目标 ZIP。不要删除 DLC、Update 或游戏存档；详细步骤见 [INSTALL.md](INSTALL.md#6-回滚到-p415-或-p416)。

## 设计与证据

- [P4.17 更新内容、兼容性与发布说明](RELEASE-PAGE.md)
- [P4.17 设计与验收说明](docs/P417-DESIGN.md)
- [P4.17 数据键、位图与持久化](docs/P417-DATA-KEYS.md)
- [实现与双端实机报告](evidence/20261230-p417-map-features/REPORT.md)
- [人工核验清单](evidence/20261230-p417-map-features/MANUAL-CHECKLIST.md)
- 历史设计与视觉稿： [P4.16 宝箱手动状态设计](docs/P416-DESIGN.md)、[P4.16 宝箱键说明](docs/P416-DATA-KEYS.md)、[P4.15 可行性与缩放拆分附录](docs/20261230-P415-BAOXIANG-SHOU-DONG-BIAOJI-FEASIBILITY.md)、[P4.16 宝箱五列视觉稿](docs/P4.16-chest-status-table-wireframe.svg)、[P4.15 采集点九列视觉稿](docs/P4.15-popup-final-reference-wireframe.svg)

## 仓库导航

```text
native/          Android arm64-v8a 插件源码
follow/ shared/  继承的跟随/共享数据、字库与 manifest 模板
tools/ spec/     Windows Zig 构建、资源打包、宝箱键表与规格
tests/           包、键表与静态门禁
diagnostics/     P4.17 功能/几何门禁
docs/            设计、数据键、可行性附录与视觉稿
evidence/        A/B 构建记录、门禁 JSON、截图、原始日志与验收报告
```

`.dsmod.zip` 与 `.so` 不进入 Git；最新 P4.17 包仅由 `0.01-rc` 预发布资产提供。两次独立构建、门禁结果和设备验收过程见 [实现与双端实机报告](evidence/20261230-p417-map-features/REPORT.md)。
