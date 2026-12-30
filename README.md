# XC2-Duo P4 · 1.1.0-map-preview.17

## 项目定位

面向 Xenoblade Chronicles 2 日版的离线双屏地图预览 Companion 插件。它通过 `.dsmod.zip` 为 Peanuts QA 与 Eden Duo 提供离线地图、本地宝箱状态和缩放拆分标点，不依赖玩家定位、运行时坐标或额外 APK。

- GitHub 仓库：<https://github.com/DokiOnjouji/xb2-duo>
- 当前预发布：<https://github.com/DokiOnjouji/xb2-duo/releases/tag/0.01-rc>（`0.01-rc`，仅提供最新 P4.17 包；不是稳定版 GitHub Release）
- 安装、校验、退出与回滚：[INSTALL.md](INSTALL.md)
- 详细更新、兼容性与发布说明：[RELEASE-PAGE.md](RELEASE-PAGE.md)
- 版本索引：[CHANGELOG.md](CHANGELOG.md)

本仓库保存源码、文档与验收证据，不提交 `.dsmod.zip` 包或 `.so` 模块；当前候选包只通过 `0.01-rc` 预发布提供。

## 功能状态

状态说明：`✔` 表示当前已实现；“计划中”表示尚未交付，不承诺版本或时间。

| 功能名称 | 状态 | 说明 |
|---|---|---|
| 离线双屏地图 | ✔ | 在宿主副屏浏览 90 张离线地图、本地资料与索引、筛选结果及独立弹窗；不依赖玩家定位或运行时坐标。 |
| 地图标点筛选与弹窗 | ✔ | 按版本、地区、楼层和分类筛选地图标点，打开单点/分组弹窗查看掉落、采集或点位资料。 |
| 多点位列表弹窗 | ✔ | 提供多点位列表弹窗，可在单点/分组弹窗之外查看多个点位。 |
| 宝箱本地状态 | ✔ | 按离线宝箱条目保存本地“已打开/未打开”；手动标记只写插件本地配置，不写游戏存档。 |
| 宝箱五列与采集点九列表格 | ✔ | 宝箱使用五列表格并按宝箱级字段显示，采集点使用九列网格；宝箱状态是本地记录，不是游戏真实开箱状态。 |
| 缩放拆分与重新聚合 | ✔ | 缩小时按网格聚合；放大到阈值后按离线坐标拆分独立标点，拥有自己的命中、弹窗和宝箱状态，缩回后重新聚合。 |
| 资料页搜索、分页与分类优化 | 计划中 | 任务、敌人、采集/打捞、物品/武器、商店及“花的零件”等资料页的搜索、分页、分类与导航后续优化，以及采集/打捞搜索与地图联动、地图高亮。 |
| 任务追踪 | 计划中 | 规划中的任务追踪功能，当前尚未实现。 |
| 地图人物追踪 | 计划中 | 规划中的地图人物追踪功能，当前尚未实现。 |
| 现有能力边界完善 | 计划中 | 继续完善地图标点筛选与弹窗、宝箱本地状态、缩放拆分的边界场景和可用性；不改变不写存档、不依赖定位/运行时坐标/额外 APK 的约束。 |

P4.17 的具体交互参数、已验证结果和已知边界见 [RELEASE-PAGE.md](RELEASE-PAGE.md)；上表不构成发布时间承诺。

## 当前下载与校验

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

## 最简安装入口

只导入 `.dsmod.zip` 插件包即可。适用游戏与宿主版本、完整前置步骤、校验、退出、回滚和故障排查分别见 [RELEASE-PAGE.md 兼容性](RELEASE-PAGE.md#兼容性) 与 [INSTALL.md](INSTALL.md)。

- **Peanuts QA：** 在游戏 `ゼノブレイド２` 的详情/Companion 中选择 **Install from file** 并选中当前 ZIP；若同版本旧构建提示 `Nothing changed`，先 Remove 当前双屏项再安装。
- **Eden Duo：** 长按游戏卡 → **附加项** → **＋ 安装** → **Dual screen mods** → 选中当前 ZIP → 确认出现 `XC2DuoP4MapPreviewCompanion-1.1.0-map-preview.17` → 返回详情点 **开始**并保留原有自定义配置。

## 使用边界

- **只导入 `.dsmod.zip`：** 不安装或替换宿主 APK，不修改宿主 ABI、游戏存档或游戏内容；保留 DLC 1..6、Update 3.0.1 与原存档。
- 同一时间只启用一个双屏插件，不要与 P3 或旧 P4 版本同时启用。
- 不恢复定位/跟随，不依赖玩家定位、运行时坐标或额外 APK。
- `0.01-rc` 只提供最新 P4.17 包；P4.15/P4.16 回滚包不随此预发布提供，也不在仓库 Git 中，回滚操作见 [INSTALL.md 的回滚章节](INSTALL.md#6-回滚到-p415-或-p416)。
- 包内 manifest 保留构建时的 `release_usable:false`；上游资源授权说明见 [RELEASE-PAGE.md](RELEASE-PAGE.md#发布说明)。
