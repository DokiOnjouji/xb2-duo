# XC2-Duo P4 · 1.1.0-map-preview.17

Xenoblade Chronicles 2 日版（Title ID `0100F3400332C000`，3.0.1，build `A1B349C65F6EC42D`）的离线双屏地图预览插件。P4.17 在 P4.15 稳定包与 P4.16 宝箱本地状态基线上，按确认视觉稿更新宝箱弹窗，并实现缩放到阈值后的离线独立标点。

- GitHub 仓库：<https://github.com/DokiOnjouji/xb2-duo>
- 预发布：<https://github.com/DokiOnjouji/xb2-duo/releases/tag/0.01-rc>（`0.01-rc`，仅附最新 P4.17 包；不是稳定版 GitHub Release）
- 安装与回滚：[INSTALL.md](INSTALL.md)
- 版本历史：[CHANGELOG.md](CHANGELOG.md)
- 发布页正文：[RELEASE-PAGE.md](RELEASE-PAGE.md)
- 实现与双端实机报告：[REPORT.md](evidence/20261230-p417-map-features/REPORT.md)
- 人工核验清单：[MANUAL-CHECKLIST.md](evidence/20261230-p417-map-features/MANUAL-CHECKLIST.md)

> **范围：** 本仓库 `main` 保存源码、校验和、设计/实现/实机报告、验收证据与复现所需数据；**不提交 `.dsmod.zip` 包**。最新 P4.17 包仅通过 `0.01-rc` 预发布提供，旧包不随本预发布发布。包内 manifest 保留构建时的 `release_usable:false`（本轮未重新构建修改），如需再利用包内上游资源请自行确认授权。

## 下载（`0.01-rc` 预发布）

| 用途 | 文件 | 大小 | 候选包 SHA-256 | 包内模块 SHA-256 |
|---|---|---:|---|---|
| **P4.17 最新候选** | [0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip](https://github.com/DokiOnjouji/xb2-duo/releases/download/0.01-rc/0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip) | 40,055,754 B | `a8498dd631a8dc45833b058ecbaab8b493f3cf608331af3a70e8c73f5996caff` | `d2235540a808cd5dee0cbd8afb5fedc18573394a75dd6542cb6aa9e91a9b3f32` |

- 校验清单：[SHA256SUMS.txt](SHA256SUMS.txt)（也随 `0.01-rc` 预发布提供）。
- `0.01-rc` 为 **预发布（pre-release）**，仅提供最新 P4.17 包，不作为稳定正式版；包保持原验收字节，未重新打包。

PowerShell 校验示例：

```powershell
$f = '0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip'
(Get-FileHash -Algorithm SHA256 -LiteralPath $f).Hash.ToLower()
# a8498dd631a8dc45833b058ecbaab8b493f3cf608331af3a70e8c73f5996caff
```

包内模块校验（不安装、不改包）：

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

## P4.17 内容

### 宝箱本地手动状态

- 每个宝箱条目按 `map_id + floor + point_id` 对应永久槽位；当前冻结数据为 **801 个宝箱点位 / 802 个宝箱条目 / 83 张含宝箱地图**。唯一同点双宝箱 `ma10a_f02|1|5532` 的两个条目各自独立。
- 永久槽位来自 `spec/chest-marks-v1.json` 与包内 `map-enhancement/chest-marks.bin`（802 槽，2048 槽容量）。
- 本地位图为 67 个 31 位块 `xc2.chest.b0..b66`，由 manifest `persist_flags` 管理的宿主配置文件保存；模块单脏块发布、回读确认，只写插件本地配置，不写游戏存档或内存。
- 未打开为分类色箱形；已打开为低饱和、半透明灰蓝 + 去饱和外环 + 明确对勾，选中金环独立叠加。混合/部分打开聚合不冒充全开。

### P4.16 五列宝箱表格

- 表头固定：`掉落物`、`数量`、`场景技能等级要求`、`出现条件`、`标记打开`；列宽比例 31% / 15% / 24% / 15% / 15%。
- 每个掉落物单独一行；技能、条件、标记打开各为一个跨全部掉落行的**宝箱级合并单元格**，每张表只绘制和交互一次，不在每个掉落行重复。
- 每张宝箱表在“标记打开”列内有自己的按钮：未打开显示“标记打开”，已打开显示“取消标记”，点击切换同一槽位，弹窗保持打开、滚动位置不变。
- 旧的底部共享手动条、上一张/下一张选择器已移除；多宝箱弹窗中各表各自独立。
- 采集点继续使用 P4.15 已确认的九列网格与按类型独立表格，列宽、配色、行结构不变。

### 缩放拆分 / 聚合

- 聚合态沿用固定 16×16 网格；`z ≥ 1.80` 拆成按离线坐标的独立标点，拆分态仅 `z ≤ 1.70` 回到聚合（10% 滞回）。
- 拆分态按离线 `pid` 升序为每个可见点绘制一个独立标点；重叠点有 58 图像像素最小间隔的稳定显示偏移，偏移只属于当前视图，不入持久化。
- 独立点命中半径 48 逻辑像素（聚合点 58），独立点弹窗只显示该点自己的条目与宝箱状态。
- 不依赖玩家定位、运行时坐标、额外 APK、host-sim 或 WSL；地图内没有新增缩放条，也没有 32/64 自适应网格。
- 切图、切楼层、筛选切换会清理旧弹窗；弹窗打开时宿主使用非缩放的模态表格层，关闭后才可双指缩放，Sample 仍对实际缩放变化执行防御性弹窗清理。

### 保持不变

- 资料页、任务/敌人/采集/打捞资料索引、`doc-index.bin`、33 张本地资料图/2 个源快照、`point-details.bin`、90 张底图、262 个继承数据/字库均未改；`.17` 与 `.16` 的 399 个成员中，除模块与 5 个版本身份文件外，其余 **393** 个逐字节一致。
- 不恢复定位/跟随，不改游戏内容或存档。

## 安装摘要

只需要在宿主中导入 `.dsmod.zip` 插件包，**不需要安装/替换 APK，不修改宿主 ABI，不修改游戏存档**。

- **Peanuts QA 0.2.2.1**：下载 `0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip`，打开 Peanuts → 游戏 `ゼノブレイド２` 详情/Companion → **Install from file** → 选该 ZIP → 确认 → Play。若已装了同版本但不同构建且提示 `Nothing changed`，先在 Companion 中 Remove 当前项再安装。
- **Eden Duo 1.4.2**：长按游戏卡 → **附加项** → **＋ 安装** → 选 **Dual screen mods** → 选该 ZIP。附加项应出现 `XC2DuoP4MapPreviewCompanion-1.1.0-map-preview.17`。返回详情点 **开始**，在“载入配置”确认你原有的自定义配置。
- 保持 DLC 1..6、Update 3.0.1 和原有存档不动；同一时间只启用一个双屏插件，不要与 P3/旧 P4 版本同时启用。
- 完整步骤、校验、退出、回滚和故障排查：[INSTALL.md](INSTALL.md)。

### 回滚摘要

| 目标 | 包名 | 大小 | 包 SHA-256 | 模块大小 | 模块 SHA-256 |
|---|---|---:|---|---:|---|
| P4.16（仅宝箱手动状态，旧宝箱九列表格） | `0100F3400332C000-XC2JP-1.1.0-map-preview.16.dsmod.zip` | 40,052,798 B | `20972f92ee8e7acba2d26a3ea6aaa6b2c1aa0145baf48b8dd2308e154e2a3ba0` | 168,672 B | `2110cdef029b51c6e73310c95914be769e8d6743846a8eee86cdb4703996736d` |
| P4.15（九列表格稳定基线，不含 .16/.17 功能） | `0100F3400332C000-XC2JP-1.1.0-map-preview.15.dsmod.zip` | 40,032,688 B | `bc3b849379d79de87d19374eccf86637b5895b8fbeb5bac13683669ed3b03659` | 158,728 B | `070a20703446f09c086a0f14ee2298baa23169881a42ce5a7bc22f4cdcacd919` |

两个回滚包不随 `0.01-rc` 预发布提供，也不存在于本仓库 Git 中；请使用此前保留的原验收 ZIP，并按上表大小与哈希核对。Peanuts 通过 Companion 的 Install from file（必要时先 Remove 当前 `.17`）；Eden Duo 在附加项删除当前 P4.17 项后，以 **Dual screen mods** 安装目标 ZIP。不要删除 DLC、Update 或游戏存档；详细步骤见 [INSTALL.md](INSTALL.md#6-回滚到-p415-或-p416)。

## 验证摘要

| 检查 | 结果 |
|---|---|
| Windows Zig 两次独立构建 A/B | 字节一致；40,055,754 B，SHA-256 `a8498dd6…96caff` |
| 包完整性门禁 `tests/verify_p4.py` | **43/43 PASS** |
| P4.17 功能/几何门禁 `diagnostics/verify_p417_changes.py` | **32/32 PASS**；1,726 个筛选 3 单元最大适配高 672 px（≤688） |
| 槽位键表测试 `tests/test_p4_chestmarks.py` | **6/6 OK** |
| Peanuts QA 0.2.2.1 ADB 实机 | 标记/取消、重启保持、放大拆分、独立点点击/状态、重新聚合、再次拆分、切图/切楼层/筛选清理均通过 |
| Eden Duo 1.4.2 ADB 实机 | 同一组核心验收通过；原生日志确认 `z=1.844` 拆分、`z=1.685` 重新聚合、`Restore ... b10=1048576` |
| 游戏存档 | Peanuts 两文件 SHA-256 前后相同；Eden 用户/系统存档文件重启前后逐项相同 |

证据目录：[evidence/20261230-p417-map-features/](evidence/20261230-p417-map-features/)（A/B 构建记录、门禁 JSON、双端截图、persist JSON、原始宿主日志压缩包及 P4 模块诊断摘录）。未直接覆盖的设备边界项（弹窗模态层下无法同时缩放、同点双宝箱真机、宿主写失败/坏键表、4× 极限性能）在 [人工核验清单](evidence/20261230-p417-map-features/MANUAL-CHECKLIST.md) 中如实列出。

## 设计与数据

- [P4.17 设计与验收说明](docs/P417-DESIGN.md)
- [P4.17 数据键、位图与持久化](docs/P417-DATA-KEYS.md)
- [P4.16 宝箱手动状态设计（历史基线）](docs/P416-DESIGN.md)
- [P4.16 宝箱键说明（历史基线）](docs/P416-DATA-KEYS.md)
- [P4.15 可行性与缩放拆分附录](docs/20261230-P415-BAOXIANG-SHOU-DONG-BIAOJI-FEASIBILITY.md)
- 视觉稿：[P4.16 宝箱五列状态表](docs/P4.16-chest-status-table-wireframe.svg)、[P4.15 采集点九列表](docs/P4.15-popup-final-reference-wireframe.svg)

## 仓库内容与复现

```text
docs/            P4.17/P4.16 设计、数据键、可行性附录与视觉稿
evidence/        P4.17 A/B 构建、门禁、截图、日志、persist/存档记录
native/          Android arm64-v8a 插件源码
follow/ shared/  P4 继承的跟随/共享数据、字库与 manifest 模板
tools/ spec/     Windows Zig 构建、资源打包、宝箱键表与规格
tests/           包/键表/静态门禁
diagnostics/     P4.17 功能门禁
```

`.dsmod.zip` 包与 `.so` 模块不提交到 Git；最新 P4.17 包只在 `0.01-rc` 预发布资产中提供，构建产物由本地 `build-release/` 生成。

复现（Windows，Python 3.12，Zig 0.13.0；构建还需要外部 `xc2-local` 资源目录，默认 `..\..\xc2-local`；将 `--zig` 指向本机 `zig.exe`）：

```powershell
python tools\build_windows.py --build-dir build-release\repro-final-a --publish --zig C:\path\to\zig.exe
python tools\build_windows.py --build-dir build-release\repro-final-b --zig C:\path\to\zig.exe
python tests\verify_p4.py
python diagnostics\verify_p417_changes.py
python tests\test_p4_chestmarks.py
```

回归结果与设备过程详见 [实现与实机报告](evidence/20261230-p417-map-features/REPORT.md)。

## 版本与兼容性

- 适用：Xenoblade Chronicles 2 **日版 3.0.1**，Title ID `0100F3400332C000`，build `A1B349C65F6EC42D`，Android arm64-v8a；Peanuts QA `0.2.2.1`、Eden Duo `1.4.2`（均已在 Retroid Pocket Duo Lite Plus / Android 16 实机验收）。
- 完整历史摘要见 [CHANGELOG.md](CHANGELOG.md)。
- 当前公开仓库由项目维护者指示用于保存源码、验收报告与证据；版本尚未达到稳定 Release 状态，`0.01-rc` 仅为预发布，只提供最新 P4.17 包。P4.17 候选包保持原验收字节未改。资源上游为 `https://xenoblade2.cn/`（用户指定 `xc2-local`）；本仓库不声明对上游资源的额外授权。
