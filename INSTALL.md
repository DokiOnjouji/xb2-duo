# P4.18.26 安装、校验、卸载与回滚

适用：Xenoblade Chronicles 2 **日版 3.0.1**（Title ID `0100F3400332C000`，build `A1B349C65F6EC42D`），Android arm64-v8a；正式 **Peanuts 0.2.3**（`dev.nxnative.android.peanuts`）与 **Eden Duo 1.4.2**（`dev.igawa6.edenduo`）。两端均已在 Retroid Pocket Duo Lite Plus / Android 16 上完成 P4.18.26 实机验收。

> **只需要导入 `.dsmod.zip` 插件包。** 不要安装/替换 Peanuts 或 Eden 的 APK，不要修改宿主 ABI、游戏内存或游戏存档。DLC 1..6、Update 3.0.1 和现有存档保持不动。

> 资源说明：P4.18.26 包保持验收字节，包内 map manifest 仍保留 `release_usable:false`。最新 `.26` 包通过新 `0.0.2-rc` **预发布**提供（当前推荐下载），既有 `0.01-rc` Release 保留；本预发布不额外声明上游资源的再分发授权。上游资源来自项目维护者指定的 `xc2-local`（<https://xenoblade2.cn/>）。

## 1. 下载与校验

### P4.18.26 当前版本

| 项目 | 值 |
|---|---|
| 文件 | `0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip` |
| 预发布下载 | <https://github.com/DokiOnjouji/xb2-duo/releases/download/0.0.2-rc/0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip> |
| 仓库内 | 不提交 `.dsmod.zip` / `.so`；由 `0.0.2-rc` 预发布资产提供（既有 `0.01-rc` 保留） |
| ZIP 大小 | **40,109,810 B**（400 个成员，40 MiB 硬上限内） |
| ZIP SHA-256 | **`07088f960fcee7f3ccb6928dbf2ca86b4afd70f26df6c5d321611a9c4860fa11`** |
| 包内模块 | `dualscreen/modules/android-arm64-v8a/0100F3400332C000.so` |
| 模块大小 | **237,832 B** |
| 模块 SHA-256 | **`36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf`** |

校验清单：[SHA256SUMS.txt](https://github.com/DokiOnjouji/xb2-duo/releases/download/0.0.2-rc/SHA256SUMS.txt)，452 B，文件本身 SHA-256 `64ea0777ee4fecdf8dbd4148e567fe3746999cebd40c36581dc9526a4de94036`；其内容列出上述 ZIP 与模块摘要。

```powershell
$f = '0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip'
(Get-FileHash -Algorithm SHA256 -LiteralPath $f).Hash.ToLower()
# 期望 07088f960fcee7f3ccb6928dbf2ca86b4afd70f26df6c5d321611a9c4860fa11
```

Linux / macOS：`sha256sum 0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip`。  
已下载 ZIP 与 `SHA256SUMS.txt` 同目录时也可运行 `sha256sum -c SHA256SUMS.txt`。  
设备上的校验（可选，只读）：

```powershell
adb -s <serial> shell sha256sum /sdcard/Download/0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip
```

核对包内模块哈希（Windows PowerShell，只读 ZIP）：

```powershell
$z = [IO.Compression.ZipFile]::OpenRead((Resolve-Path '0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip'))
try {
  $e = $z.GetEntry('dualscreen/modules/android-arm64-v8a/0100F3400332C000.so')
  $s = $e.Open()
  try { [Convert]::ToHexString([Security.Cryptography.SHA256]::Create().ComputeHash($s)).ToLower() } finally { $s.Dispose() }
  # 期望 36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf
} finally { $z.Dispose() }
```

### 回滚包（不随 0.0.2-rc / 0.01-rc 提供）

以下包仅保留在文档中，不上传到 Release 资产、不提交 Git；请使用此前保留的原验收 ZIP 并先核对大小与哈希。

| 目标 | 包名 | ZIP 大小 | ZIP SHA-256 | 模块大小 | 模块 SHA-256 |
|---|---|---:|---|---:|---|
| P4.18.25（搜索 hidden 过滤修复基线） | `0100F3400332C000-XC2JP-1.1.0-map-preview.25.dsmod.zip` | 40,109,710 B | `2d9b82dff9c64241727284b4e56d09b36a205d9fe721ced98129acca9f41bbe9` | 237,608 B | `75275cd9c151d2be8b9b94c9d05c45f340ba528789f6cd7ae2dec14cac6bf6ba` |
| P4.18.24（返回/弹窗回归修正基线） | `0100F3400332C000-XC2JP-1.1.0-map-preview.24.dsmod.zip` | 40,109,961 B | `ba15c458045f9bf8aa2cdad801cf7cb6f4012e4c5736aba6378a88a4941807c1` | 237,960 B | `88107886f803ddcc5befb6ce8d09ae9387b973330a8bd21a2badf937ffc03813` |
| P4.17（地图/宝箱/缩放基线） | `0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip` | 40,055,754 B | `a8498dd631a8dc45833b058ecbaab8b493f3cf608331af3a70e8c73f5996caff` | 172,984 B | `d2235540a808cd5dee0cbd8afb5fedc18573394a75dd6542cb6aa9e91a9b3f32` |

- P4.18.25/P4.18.24 的原始验收宿主为正式 Peanuts 0.2.3 与 Eden Duo 1.4.2。
- P4.17 的原始验收宿主为 **Peanuts QA 0.2.2.1** 与 Eden Duo 1.4.2；P4.17 没有在正式 Peanuts 0.2.3 上重新做回滚验收，不应把 QA 记录移作正式版证据。
- `0.0.2-rc` 与保留的 `0.01-rc` 都只提供 `.26` 包与校验清单，不提供以上回滚包的下载；只切换双屏插件，不卸载 APK，不删 DLC、Update 或存档。

## 2. 安装前

1. 确认宿主：Peanuts 为正式 `dev.nxnative.android.peanuts` **0.2.3**；Eden 为 `dev.igawa6.edenduo` **1.4.2**。不要用 Peanuts QA 0.2.2.1 代替 `.26` 的双端验收宿主。
2. 将 `.26` ZIP 放入设备 `/sdcard/Download/`，确保剩余空间充足（约 40 MB）。按上一节核对 ZIP 与模块 SHA-256。
3. 在游戏内正常保存，并通过宿主 UI 退出正在运行的游戏；不要在存档写入时强杀进程。保留当前可用的回滚 ZIP。
4. 确认同一时间只有一个双屏 Companion/Add-on 生效。已有旧 P4 或 P3 双屏项时，只按对应宿主流程处理该附加项，不删除 DLC、Update 或存档。
5. 回滚/重装前保留旧包；本指南不要求卸载或替换宿主应用。

## 3. 在正式 Peanuts 0.2.3 安装 P4.18.26

正式 Peanuts 0.2.3 的 Companion 页没有新文件选择入口；已验收的安装方式是使用**正式包自带的官方控制接口** `dev.peanuts.ctl.Command`。它调用与 Settings 的 `Install from file` 相同的 `dev.peanuts.CompanionImport` / `Installer`，不是 QA 宿主，也不需要手改安装目录。

1. 用 USB 连接掌机并开启 USB 调试，确认 `adb devices` 能看到设备（下列命令中的 `<serial>` 替换为实际序列号）。以下命令在电脑 PowerShell / 终端执行。
2. 确保游戏没有运行。可以在 Peanuts 游戏面板使用 **Stop**，或调用官方停止命令：

```powershell
adb -s <serial> shell am start -n dev.nxnative.android.peanuts/dev.peanuts.ctl.Command -e id p41826-stop -e cmd game -e do stop -e confirm true
```

3. 将 ZIP 推送到设备 `Download`；若已用文件管理器放入可跳过，但仍建议核对设备端哈希：

```powershell
adb -s <serial> push '0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip' '/sdcard/Download/0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip'
adb -s <serial> shell sha256sum '/sdcard/Download/0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip'
# 期望 07088f96…860fa11
```

4. 调用正式包内置安装入口：

```powershell
adb -s <serial> shell am start -n dev.nxnative.android.peanuts/dev.peanuts.ctl.Command -e id p41826-install -e cmd companion -e do install -e path '/sdcard/Download/0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip' -e confirm true
```

5. 若安装尚未落盘，把 Peanuts 主界面拉到前台并等待几秒，直到官方状态记录返回 `ok=true`：

```powershell
adb -s <serial> shell monkey -p dev.nxnative.android.peanuts -c android.intent.category.LAUNCHER 1
adb -s <serial> shell cat /sdcard/Android/data/dev.nxnative.android.peanuts/files/ctl/status.json
```

   在 `status.json` 的 `results` 中查找本次 `id`；`ok:true`、`pending:false` 为完成。设备已经是同版本 `.26` 时会返回 `changed:false` / `installed already ... Nothing changed`，这表示活动包正确。

6. 核对已安装版本与活动模块：

```powershell
adb -s <serial> shell cat /sdcard/Android/data/dev.nxnative.android.peanuts/files/packs/peanuts/XC2JP/installed.json
# "version": "1.1.0-map-preview.26"

adb -s <serial> shell sha256sum /sdcard/Android/data/dev.nxnative.android.peanuts/files/packs/peanuts/XC2JP/dualscreen/modules/android-arm64-v8a/0100F3400332C000.so
# 期望 36ae0d8b…0331cf
```

7. 启动游戏（用主界面，或官方控制接口）：

```powershell
adb -s <serial> shell am start -n dev.nxnative.android.peanuts/dev.peanuts.ctl.Command -e id p41826-play -e cmd play -e title_id 0100F3400332C000
```

   进入游戏后辅助屏页眉应为 `XC2-Duo P4 资源增强预览 / 日版 v1.1.0-map-preview.26 · 离线只读`。

> **同版本覆盖提示：** 如果 Peanuts 提示 `Nothing changed` 而活动版本/模块不是本次 `.26` Release，先退出游戏，使用宿主 UI 的 Remove 或官方 `cmd=companion do=remove title_id=0100F3400332C000 confirm=true` 只移除当前 P4 双屏项，再按上述步骤选择本次 ZIP。Remove 只移除 Companion，不删除游戏、DLC、Update 或存档；不要手动删除安装目录。

## 4. 在 Eden Duo 1.4.2 安装 P4.18.26

1. 启动 Eden Duo，长按游戏库中的 `ゼノブレイド２` 卡片进入游戏详情。
2. 点 **附加项**。
3. 点右下角 **＋ 安装**。
4. 在“内容类型”对话框中选择 **Dual screen mods**，再点 **安装**。
5. 在 DocumentsUI 的 **下载/Download** 选择 `0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip`，等待导入完成。
6. 返回附加项列表，确认新增/保留的 P4 行名为 `XC2DuoP4MapPreviewCompanion-1.1.0-map-preview.26`，类型为 `Dual screen mod`，同一时间只保留这一行。**不要改动** DLC `1,2,3,4,5,6` 和 Update `3.0.1`。
7. 返回游戏详情点 **开始**；在“载入配置”对话框沿用原配置（例如原来的自定义 `0.75X` / content URI），点 **确定**。若第一次确认后仍停在详情页，重新执行同一“开始→确认”，不要改配置或删存档。
8. 进入游戏并载入存档后，辅助屏页眉应为 `日版 v1.1.0-map-preview.26 · 离线只读`。

## 5. 安装后核对与控制

- 模块版本：Peanuts `installed.json` / `package.json` 或 Eden 活动 `load/` 目录名与附加项行均为 `.26`；辅助屏页眉为 `v1.1.0-map-preview.26`。
- 本地资料：两端 `doc-index.bin` SHA-256 为 `a6b4c9851e77be84c547b3863e7e947899e3647f62b2f5db7bbc238479703aeb`；`salvage-tables.bin` 为 `22fc9f8d300c786e374c844d5d520eb0df463004210d3525631cf5b674b85230`。
- 搜索快速核对：搜索全库/本体应为 7879 条；`shouye` 与 `zxzdr` 的预览/结果为 0；`zmc` 命中“捉迷藏”，`lcgl` 命中 10 个可见攻略章节，打开详情后返回原搜索页与页码。
- 宝箱本地手动状态只写宿主插件配置，不写游戏存档。Peanuts 的本地配置在宿主的 `files/peanuts-rt/dualscreen/persist/...`；Eden 由宿主的 `persist_flags` 管理。不要手工编辑这些配置或游戏存档；本发布验收未执行标记写入。
- Peanuts 结束游戏：游戏内保存后回主界面/游戏面板点 **Stop**，或使用第 3 节的官方 `game do=stop`。Eden 结束模拟：游戏内保存后按 BACK 打开漫游抽屉，选择 **退出模拟**。只有排查卡死时才强停宿主进程。

## 6. 回滚到 P4.18.25、P4.18.24 或 P4.17

动手前：在游戏中正常保存并退出；关闭正在运行的游戏/模拟。核对目标回滚包的大小、ZIP SHA-256 与模块 SHA-256（见第 1 节）；保留 `.26` ZIP 以便再升级。不要删除 DLC 1..6、Update 3.0.1 或存档。

### 6.1 Peanuts 正式版 0.2.3 回滚到 P4.18.25 / P4.18.24

1. 将此前保留的 `0100F3400332C000-XC2JP-1.1.0-map-preview.25.dsmod.zip` 或 `…preview.24.dsmod.zip` 放入 `/sdcard/Download/` 并核对哈希。
2. 确认游戏没有运行；使用正式 Peanuts 的官方 `companion do=install`，将 `path` 替换为目标 ZIP：

```powershell
adb -s <serial> shell am start -n dev.nxnative.android.peanuts/dev.peanuts.ctl.Command -e id p41826-rollback -e cmd companion -e do install -e path '/sdcard/Download/<目标回滚 ZIP 文件名>' -e confirm true
```

3. 若状态为 pending，把 Peanuts 主界面拉到前台并等待完成；核对 `installed.json` / Companion 版本为 `1.1.0-map-preview.25` 或 `1.1.0-map-preview.24`，模块哈希对应上表。
4. 启动游戏，辅助屏页眉应显示对应回滚版本。回滚只更换 Companion，不需要重装 APK；不删游戏、DLC、Update 或存档。
5. 如果安装器因同版本旧构建而提示 `Nothing changed`，先退出游戏，仅移除当前 P4 双屏项，再安装目标 ZIP。

### 6.2 Peanuts QA 0.2.2.1 回滚到 P4.17

P4.17 的原始验收宿主是 **Peanuts QA 0.2.2.1**，不是正式版 0.2.3。需要回滚到 `.17` 时：

1. 在 Peanuts QA 中退出正在运行的游戏，准备保留的原 `0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip` 并核对上表哈希。
2. 在 QA 的 Companion / Add-ons UI 选择 **Install from file**，选中 `.17` ZIP；或在 QA 宿主上使用它自带的同版官方控制接口（包名 `dev.nxnative.android.xc2duoqa`）。
3. 确认 QA Companion 中活动版本为 `1.1.0-map-preview.17`，模块 SHA-256 为 `d2235540a808cd5dee0cbd8afb5fedc18573394a75dd6542cb6aa9e91a9b3f32`；再启动游戏核对辅助屏页眉为 `.17`。
4. 这不要求卸载/重装 APK，不删除 DLC、Update 或存档。P4.17 在正式 Peanuts 0.2.3 上没有原始回滚验收记录。

### 6.3 Eden Duo 1.4.2 回滚到 P4.18.25 / P4.18.24 / P4.17

1. 在游戏中正常保存，按 BACK 打开侧边菜单，选择 **退出模拟** 回到 Eden 主界面。
2. 长按 `ゼノブレイド２` → **附加项**。
3. 只删除当前 `XC2DuoP4MapPreviewCompanion-1.1.0-map-preview.26` 这一行；**不要删除** DLC 或 Update。
4. 点 **＋ 安装** → **Dual screen mods** → 在 DocumentsUI 选择此前保留的目标回滚 ZIP（`.25`、`.24` 或 `.17`）。
5. 确认附加项只存在目标 P4 行，类型为 `Dual screen mod`；版本目录对应 `XC2DuoP4MapPreviewCompanion-1.1.0-map-preview.25` / `.24` / `.17`。
6. 返回详情点 **开始**，沿用原配置并确认；进入游戏后辅助屏页眉应为目标版本。不要在同一时间启用多个双屏 Add-on。

### 6.4 再升级回 P4.18.26

按第 3 节（Peanuts 正式版）或第 4 节（Eden）选择 `.26` ZIP 即可；不重装 APK，不删存档。`.25`、`.24`、`.17` 是文档记录的保留回滚包，不随 `0.0.2-rc` / `0.01-rc` 提供下载；不可把旧版源码或旧候选当作当前资产。

## 7. 故障排查

| 现象 | 处理 |
---|---|
| Peanuts 官方安装命令后状态仍未变 | 查看 `status.json` 的 `results` 中对应 `id`；若为 pending，拉 Peanuts 主界面到前台等待；确认 `path` 精确指向设备 `/sdcard/Download/` 下的 `.26` ZIP。 |
| Peanuts 提示 `Nothing changed` | 设备已有同版本 `.26`（正确）；若模块不是本次 Release，退出游戏并只移除当前双屏项后重新安装本次 ZIP。 |
| Eden 没有出现 `.26` 行 | 确认内容类型选 **Dual screen mods**，DocumentsUI 选中的是本次 ZIP；检查附加项页和 `load/` 目录。 |
| 首次 Eden 点“开始→确定”仍停在详情页 | 此前已记录的宿主启动现象；再次点“开始→确认自定义配置”，不要改存档/配置、不要重启掌机。 |
| 黑屏/退出/下屏没有地图 | 先正常退出游戏，关闭无关后台释放内存，重新用原配置启动；确认只启用一个双屏 Companion。 |
| 下屏版本不是 `.26` | 查看 Companion/附加项的活动版本；移除残留旧双屏项，重新选择本次 ZIP。 |
| 回滚后版本/模块不对 | 对照第 1 节回滚表检查保留 ZIP 的大小、ZIP SHA-256、模块 SHA-256；不要重命名其他版本 ZIP 冒充目标包。 |
| 手工维护/卸载 | Peanuts 在 Companion 移除 P4 项；Eden 在附加项只删除 P4 行。只移除插件，不删游戏、DLC、Update 或存档。 |

## 8. 验证、限制与证据

- `.26`：ZIP 40,109,810 B，SHA-256 `07088f960fcee7f3ccb6928dbf2ca86b4afd70f26df6c5d321611a9c4860fa11`；模块 237,832 B，SHA-256 `36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf`。
- 双端实机：正式 Peanuts 0.2.3 与 Eden Duo 1.4.2 均通过活动版本/模块哈希、搜索与 hidden 零结果、`zmc`/`lcgl` 详情返回、地图与宝箱/采集点/打捞点弹窗/物品武器入口复核；Peanuts 2 份存档、Eden persist 与 7 份存档前后哈希一致。
- 静态与数据门禁：`tests/verify_p4.py` 44/44、`tests/verify_p418_changes.py` 38/38、`tests/verify_p418_search_filter.py` 25/25；A/B 双构建 ZIP 与模块逐字节一致。
- 已知边界：仅预发布，不是稳定 Release；未实现任务状态/地图人物追踪、玩家定位/跟随；物品稀有度只在源字段存在时显示（2,573 条物品中 552 条源记录无该字段），武器不伪造稀有度；无地图点位的资料显示“暂无对应地图点位”；不依赖/不写入游戏存档、内存或运行时坐标。
- 实现说明：[P4.18 资料页信息架构与视觉设计](docs/P418-DOCS-IA-AND-VISUAL-DESIGN.md)、[IA3 确认稿](docs/P418-IA3-CONFIRMED-VISUAL-SPEC.md)、[资料页地图联动说明](docs/P418-Q5-DOCS-MAP-LINKAGE-DESIGN.md)。
- 验收报告：[P4.18.26 搜索表面与修复验证](evidence/20261231-p418-p26-search-surface-audit/REPORT.md)、[P4.18.26 双端导入验收](evidence/20261231-p418-p26-device-import-acceptance/REPORT.md)、[人工验收清单](evidence/20261231-p418-p26-device-import-acceptance/MANUAL-CHECKLIST.md)、[证据索引](evidence/README.md)。

## 9. 发布与资源说明

- GitHub 仓库：<https://github.com/DokiOnjouji/xb2-duo>；当前预发布：<https://github.com/DokiOnjouji/xb2-duo/releases/tag/0.0.2-rc>（`0.01-rc` 保留）。
- 新发布 `0.0.2-rc` 提供最新 `.26` 包与对应的 `SHA256SUMS.txt`；`0.01-rc` 保留原有的 `.26` 资产和校验清单、不删除。`P4.18.25`、`P4.18.24`、`P4.17` 的包名、大小、哈希与 Peanuts/Eden 回滚步骤保留在本文件与 [RELEASE-PAGE.md](RELEASE-PAGE.md)，不作为 `.26` 资产上传。
- 本次发布收尾不改功能、不重新构建、不重新打包；候选保持已验收字节。包内资源授权说明不因发布而自动变更。
