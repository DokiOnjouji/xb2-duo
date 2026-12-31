# XC2-Duo P4 · 1.1.0-map-preview.26

## 项目定位

面向 Xenoblade Chronicles 2（异度神剑 2）日版的离线双屏地图与资料 Companion 插件。通过 `.dsmod.zip` 为 **Peanuts 正式版 0.2.3** 和 **Eden Duo 1.4.2** 提供离线地图、本地宝箱状态、资料页、搜索和分类浏览；不依赖玩家定位、运行时坐标或额外 APK，不修改游戏存档或游戏内容。

本仓库保存源码、规格、测试、实现说明和验收证据；`.dsmod.zip` 与 `.so` 不进入 Git，由预发布资产提供。

## 功能状态

状态说明：`✔` 表示当前已实现；“计划中”表示尚未交付，不承诺版本或时间。

| 功能名称 | 状态 | 说明 |
|---|---|---|
| 离线双屏地图 | ✔ | 在宿主副屏浏览 90 张离线地图、地区、楼层和地图标点，不依赖玩家定位或运行时坐标。 |
| 地图标点筛选与弹窗 | ✔ | 按版本、地区、楼层和分类筛选；支持单点/分组弹窗、宝箱/采集点/打捞点完整弹窗与本地标记状态。 |
| 宝箱本地状态 | ✔ | 按离线槽位保存本地“已打开/未打开”，只写宿主插件配置，不写游戏存档；界面标注为手动标记。 |
| 缩放拆分与重新聚合 | ✔ | 放大到阈值后拆分独立标点，缩小后重新聚合；拆分点拥有独立命中与弹窗。 |
| 离线资料首页与分类 | ✔ | 资料首页 13 个入口、8,833 条可见资料；包含任务/攻略、异刃、敌人、宝箱、采集点、打捞点、NPC、物品/武器、商店、佣兵团、牵绊对话、挑战战斗和花的零件。 |
| 资料详情与返回 | ✔ | 列表、详情、章节/页码与表格分页；列表回详情保留分类与页码，搜索详情返回保留查询与页码。 |
| 资料搜索与 hidden 过滤 | ✔ | 首页搜索、搜索全库、本体/伊拉切换、攻略分类搜索和键盘实时预览统一使用可见资料集合；101 条 hidden 不显示、不可打开，正常可见资料可搜索、打开并返回。 |
| 资料页内的地图导航 | ✔ | 采集点/打捞点/宝箱可从资料分类进入地区、地图列表、地图与点位弹窗；详情可按既有资料地图上下文返回原弹窗。 |
| 物品/武器、挑战战斗、花的零件 | ✔ | 分类、列表、分页、详情和入口分流；物品/武器分开，挑战战斗保留源结构并展示难度字段，花的零件使用本地种类字段。 |
| 任务追踪、地图人物追踪 | 计划中 | 尚未实现，不显示虚构的任务进度或人物位置。 |
| 玩家定位 / 自动跟随 | 不提供 | 不读取运行时坐标或内存，不自动传送，不提供玩家定位。 |

## 当前下载与校验

| 文件 | 大小 | SHA-256 |
|---|---:|---|
| [0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip](https://github.com/DokiOnjouji/xb2-duo/releases/download/0.0.2-rc/0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip) | 40,109,810 B | `07088f960fcee7f3ccb6928dbf2ca86b4afd70f26df6c5d321611a9c4860fa11` |
| [SHA256SUMS.txt](https://github.com/DokiOnjouji/xb2-duo/releases/download/0.0.2-rc/SHA256SUMS.txt) | 452 B | `64ea0777ee4fecdf8dbd4148e567fe3746999cebd40c36581dc9526a4de94036` |

包内模块：`dualscreen/modules/android-arm64-v8a/0100F3400332C000.so`，**237,832 B**，SHA-256 `36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf`。

当前推荐下载为 `0.0.2-rc`，是**预发布（pre-release）**，提供 `.26` 包与匹配的校验清单；原有 `0.01-rc` Release 保留不删除，ZIP 保持同一验收字节。P4.18.25、P4.18.24、P4.17 回滚包不在这些预发布资产中，包信息与操作步骤见 [INSTALL.md](INSTALL.md)。本包不重新构建。

```powershell
$f = '0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip'
(Get-FileHash -Algorithm SHA256 -LiteralPath $f).Hash.ToLower()
# 07088f960fcee7f3ccb6928dbf2ca86b4afd70f26df6c5d321611a9c4860fa11

$z = [IO.Compression.ZipFile]::OpenRead((Resolve-Path $f))
try {
  $e = $z.GetEntry('dualscreen/modules/android-arm64-v8a/0100F3400332C000.so')
  $s = $e.Open()
  try { [Convert]::ToHexString([Security.Cryptography.SHA256]::Create().ComputeHash($s)).ToLower() } finally { $s.Dispose() }
  # 36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf
} finally { $z.Dispose() }
```

## 最简安装入口

只导入 `.dsmod.zip`，不安装或替换宿主 APK，不改游戏存档、内存或游戏内容；保持 DLC 1..6、Update 3.0.1 和原存档。安装前结束正在运行的游戏。完整校验、退出、回滚与故障排查见 [INSTALL.md](INSTALL.md)。

- **Peanuts 正式版 0.2.3：** 将 ZIP 放入设备 `Download`；通过正式包内置的官方 `dev.peanuts.ctl.Command` 接口执行 `companion do=install path=/sdcard/Download/0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip confirm=true`，确认版本为 `1.1.0-map-preview.26` 后启动游戏。官方 0.2.3 的 Companion 页不提供新文件选择；完整命令见 INSTALL。
- **Eden Duo 1.4.2：** 长按游戏卡 → **附加项** → **＋ 安装** → **Dual screen mods** → 在 DocumentsUI 选择该 ZIP → 确认出现唯一的 `XC2DuoP4MapPreviewCompanion-1.1.0-map-preview.26` → 返回详情点 **开始**并沿用原自定义配置。

同一时间只启用一个双屏 Companion/Add-on。详细功能、兼容性和验证结果见 [RELEASE-PAGE.md](RELEASE-PAGE.md)。
