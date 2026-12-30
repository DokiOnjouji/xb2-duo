# P4.17 安装、校验、卸载与回滚

适用：Xenoblade Chronicles 2 **日版 3.0.1**（Title ID `0100F3400332C000`，build `A1B349C65F6EC42D`），Android arm64-v8a；**Peanuts QA 0.2.2.1** 与 **Eden Duo 1.4.2**。两者均已在 Retroid Pocket Duo Lite Plus / Android 16 上完成实机验收。

> **只需要导入 `.dsmod.zip` 插件包。** 不要安装/替换 Peanuts 或 Eden 的 APK，不要修改宿主 ABI，不要修改游戏存档或内存。DLC 1..6、Update 3.0.1 和现有存档保持不动。

> 资源说明：P4.17 包保持原验收字节不变，manifest 仍保留构建时的 `release_usable:false`；最新 P4.17 包仅通过 `0.01-rc` **预发布**提供，不额外声明上游资源的再分发授权。

## 1. 下载与校验

### P4.17 当前版本

| 项目 | 值 |
|---|---|
| 文件 | `0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip` |
| `0.01-rc` 预发布下载 | <https://github.com/DokiOnjouji/xb2-duo/releases/download/0.01-rc/0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip> |
| 仓库内 | 不提交 `.dsmod.zip`；由 `0.01-rc` 预发布资产提供 |
| 大小 | **40,055,754 B** |
| 候选包 SHA-256 | **`a8498dd631a8dc45833b058ecbaab8b493f3cf608331af3a70e8c73f5996caff`** |
| 包内模块大小 | 172,984 B |
| 包内模块 SHA-256 | **`d2235540a808cd5dee0cbd8afb5fedc18573394a75dd6542cb6aa9e91a9b3f32`** |

### 回滚包（不随 0.01-rc 预发布提供）

| 目标版本 | 包名 | 大小 | 候选包 SHA-256 | 模块 SHA-256 |
|---|---|---:|---|---|
| P4.16（宝箱本地手动状态基线，旧宝箱九列表格） | `0100F3400332C000-XC2JP-1.1.0-map-preview.16.dsmod.zip` | 40,052,798 B | `20972f92ee8e7acba2d26a3ea6aaa6b2c1aa0145baf48b8dd2308e154e2a3ba0` | `2110cdef029b51c6e73310c95914be769e8d6743846a8eee86cdb4703996736d` |
| P4.15（稳定九列弹窗基线，不含 .16/.17 功能） | `0100F3400332C000-XC2JP-1.1.0-map-preview.15.dsmod.zip` | 40,032,688 B | `bc3b849379d79de87d19374eccf86637b5895b8fbeb5bac13683669ed3b03659` | `070a20703446f09c086a0f14ee2298baa23169881a42ce5a7bc22f4cdcacd919` |

`0.01-rc` 预发布**只提供最新 P4.17 包**，不提供 P4.16/P4.15 的下载链接；这两个 ZIP 也不提交到仓库 Git。回滚时请使用此前保留的原验收 ZIP，并用上表核对大小、候选包 SHA-256 与模块 SHA-256。`0.01-rc` 是预发布而不是稳定正式版。

校验清单：[SHA256SUMS.txt](SHA256SUMS.txt)。

### 下载后校验

Windows PowerShell：

```powershell
$f = '0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip'
(Get-FileHash -Algorithm SHA256 -LiteralPath $f).Hash.ToLower()
# 期望 a8498dd631a8dc45833b058ecbaab8b493f3cf608331af3a70e8c73f5996caff
```

Linux / macOS：`sha256sum 0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip`，得到相同的 64 位十六进制摘要。  
Android/adb（可选，仅用于核对设备上的文件）：`adb shell sha256sum /sdcard/Download/0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip`。

## 2. 安装前

1. 确认宿主版本是 Peanuts QA **0.2.2.1**（`dev.nxnative.android.xc2duoqa`）或 Eden Duo **1.4.2**（`dev.igawa6.edenduo`）。不要用 Peanuts Native 0.2.3 代替 QA 的验收/安装路径。
2. 将 `.dsmod.zip` 下载到设备 `Download` 目录。文件较大（约 40 MB），确保剩余空间充足。
3. 通过宿主自身功能正常保存游戏并退出正在运行的游戏；不要在写入中途强杀。
4. 确认同一时间只有 **一个** 双屏 Companion/Add-on 生效。已有旧的 P4 `.15`/`.16`、P3 `1.0.0` 或 `0.8.0-rc1` 时，先按回滚/移除步骤只切换插件，不删除 DLC、Update 或存档。
5. 回滚/重装前保留原 `.dsmod.zip`；本指南不要求卸载宿主应用。

## 3. 在 Peanuts QA 0.2.2.1 安装 P4.17

1. 启动 Peanuts QA，进入游戏库。
2. 选择 `ゼノブレイド２` 的游戏详情，进入 **Companion** 页（不同 UI 布局下可从游戏卡或 Companion 卡进入）。
3. 点 **Install from file**（本地 `.dsmod.zip`；不需要联网）。
4. 在系统 DocumentsUI 的 **下载/Download** 中选择 `0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip`，确认安装。
5. 返回 Companion 页，确认版本显示 `1.1.0-map-preview.17`。这里只替换/安装双屏插件；基座游戏、DLC、Update 和存档不变。
6. 启动游戏。进入游戏后辅助屏地图页眉应为 `XC2-Duo P4 资源增强预览 / 日版 v1.1.0-map-preview.17 · 离线只读`。
7. 首次快速核对：打开一个宝箱标点，应看到五列表格和“标记打开”按钮；点击后按钮变“取消标记”，关闭弹窗后对应地图标点变灰蓝对勾；再打开点“取消标记”应恢复未打开。

> **同版本覆盖提示（本轮实机遇到）：** 如果设备已经装了另一份同为 `1.1.0-map-preview.17` 但模块构建不同的包，Peanuts 安装器会提示 `Nothing changed`。没有正在运行的游戏时，在 Companion 中先 **Remove** 当前双屏项，再重新 **Install from file** 选本次 Release 的 ZIP。Remove 只移除 Companion 包，不会删除游戏、DLC、Update 或存档。

## 4. 在 Eden Duo 1.4.2 安装 P4.17

1. 启动 Eden Duo，长按游戏库中的 `ゼノブレイド２` 卡片进入游戏详情。
2. 点 **附加项**。
3. 点右下角 **＋ 安装**。
4. 在“内容类型”对话框中选择 **Dual screen mods**，再点 **安装**。
5. 在 DocumentsUI 的 **下载/Download** 中选择 `0100F3400332C000-XC2JP-1.1.0-map-preview.17.dsmod.zip`，等待导入完成。
6. 返回附加项列表，确认新增一行 `XC2DuoP4MapPreviewCompanion-1.1.0-map-preview.17`，类型为 `Dual screen mod`。**不要改动** DLC `1,2,3,4,5,6`（保持开启）和 Update `3.0.1`。
7. 返回游戏详情点 **开始**。在“载入配置”对话框中选择你原有的配置（如自定义 `0.75X`/原 content URI），点 **确定**。
8. 进入游戏并载入存档后，辅助屏页眉应为 `日版 v1.1.0-map-preview.17 · 离线只读`；按上面同样的宝箱五列表格/标记/取消和缩放拆分步骤快速核对。

> **注意：** 只安装 `Dual screen mods` 的 `.dsmod.zip`；不要安装或替换 Eden APK，不要手工改 Eden 配置/存档。不要同时启用旧 P4/P3 双屏 add-on。

## 5. 安装后核对与控制

- 模块身份：辅助屏页眉版本为 `v1.1.0-map-preview.17`，区域为日版，Title ID/build 只支持 `0100F3400332C000` / `A1B349C65F6EC42D`。
- 宝箱本地手动状态只写宿主的插件本地配置：Peanuts 目录为 `files/peanuts-rt/dualscreen/persist/0100F3400332C000/XC2-Duo_P4_Map_Preview.json`（应用数据目录下，不是游戏存档）；Eden 由宿主的 `persist_flags` 管理其内部本地配置。不要手工编辑这些配置或游戏存档。
- 完全退出后重新启动游戏/宿主，打开过的宝箱仍应显示对勾，说明本地配置已写回并被读回。
- Peanuts 建议在游戏内正常保存后返回主界面，并在其游戏面板使用 **Stop**；Eden 建议在游戏内保存后按 BACK 打开模拟器抽屉，选择 **退出模拟**。只有排查卡死时才考虑强制停止宿主进程。
- “保存中…”表示宿主配置回写尚未确认；“已保存”表示模块已读回确认。“手动标记”仅是本插件的手动记录，不是游戏真实开箱状态。

## 6. 回滚到 P4.15 或 P4.16

在动手前：**正常保存并退出游戏**，下载并在电脑/设备核对目标回滚包的 SHA-256（见第 1 节）。不要删除 DLC 1..6、Update 3.0.1 或存档。保留 P4.17 ZIP，以便再次升级。

### 6.1 Peanuts QA 回滚

1. 确保游戏没有运行。
2. 在 Peanuts Companion 中打开 **Install from file**，选择设备 Download 中的回滚 ZIP：
   - 回 P4.16：`0100F3400332C000-XC2JP-1.1.0-map-preview.16.dsmod.zip`
   - 回 P4.15：`0100F3400332C000-XC2JP-1.1.0-map-preview.15.dsmod.zip`
3. 如果当前 `.17` 是另一份构建且被当成同版本，或安装器拒绝覆盖：先在 Companion 中 **Remove** 当前 P4 双屏项，再执行 `Install from file` 选择目标 ZIP。
4. 查看 Companion 版本已变为 `1.1.0-map-preview.16` 或 `1.1.0-map-preview.15`，再启动游戏；辅助屏页眉应显示对应版本。
5. 回滚只改变双屏插件版本，**不需要重新安装 APK**，不要卸载游戏或基座 pack。

回滚后的功能预期：

- **P4.16**：保留宝箱本地手动状态；宝箱弹窗使用旧的九列样式 + 底部共享手动条；**没有** P4.17 的独立点缩放拆分。手动状态槽位/67 位图格式与 P4.17 相同，便于之后再升级。
- **P4.15**：稳定九列表格基线；**不包含** P4.16 宝箱手动状态和 P4.17 缩放拆分。P4.15 不读取这些附加功能，请以 P4.15 页面表现和其自身文档为准。

### 6.2 Eden Duo 回滚

1. 在游戏中正常保存，退出模拟到 Eden 主界面。
2. 长按 `ゼノブレイド２` → **附加项**。
3. 只删除 `XC2DuoP4MapPreviewCompanion-1.1.0-map-preview.17` 这一行；**不要删除** DLC 和 Update。
4. 点 **＋ 安装** → **Dual screen mods** → 在系统选择器中选择目标回滚 ZIP（P4.16 或 P4.15）。
5. 确认附加项只存在目标行（`...preview.16` 或 `...preview.15`），类型为 `Dual screen mod`。
6. 返回详情点 **开始**，选择原自定义配置并确认；进入游戏后辅助屏页眉应为 `v1.1.0-map-preview.16` 或 `v1.1.0-map-preview.15`。同一时间不要保留多个双屏 Add-on。

### 6.3 再升级回 P4.17 / 保留旧包

- 再升级时按第 3/4 节选择 P4.17 ZIP 即可；不需要重装 APK，不需要清存档。
- 三条版本共用同一 manifest 名 `XC2-Duo P4 Map Preview`。不要为了切换版本手工改或删宿主 persist/存档。
- 回滚包来自此前保留的验收候选；本轮只重新校验了文件大小/SHA-256 与下载，不声称“重新做了一遍旧版本实机验收”。

## 7. 故障排查

| 现象 | 处理 |
|---|---|
| Peanuts 提示 `Nothing changed` / 版本没变 | 常见于同版本但不同构建的旧 `.17`。退出游戏，Companion 中 Remove 当前双屏项后，用本次 Release 的 ZIP 重新 Install from file。 |
| Companion/附加项里同时有旧 P4、P3 多个条目 | 只保留目标版本一个双屏项，其余按各宿主正常 UI 删除；不要碰 DLC/Update。 |
| Eden 没有出现 `.17` 行 | 确认内容类型选了 **Dual screen mods**，且选的是本次 Release ZIP；查看附加项页版本号，重新打开游戏并载入配置。 |
| 启动时提示“载入配置” | 选原自定义配置（保留原 content URI/分辨率设置）并确定；不要改游戏文件或宿主数据来绕过。 |
| 黑屏、退出或下屏没有地图 | 先正常退出游戏，释放后台内存/重开宿主，再用原配置启动；确认只启用一个双屏插件。 |
| 下屏版本不是 `.17` | 查看 Companion/附加项中的活动版本，移除残留旧双屏项，重新选择本次 ZIP 安装。 |
| 标记后显示“保存中…”不消失 | 宿主本地配置写回未确认；检查宿主存储权限/空间，正常退出宿主后重开再核对。不要直接改游戏存档。 |
| 维护/卸载 | Peanuts 在 Companion Remove 当前双屏项；Eden 在附加项删除 P4 行。只移除插件，不删除游戏、DLC、Update 或存档。 |

## 8. 验证、限制与证据

- 候选包：40,055,754 B，SHA-256 `a8498dd631a8dc45833b058ecbaab8b493f3cf608331af3a70e8c73f5996caff`；模块 172,984 B，SHA-256 `d2235540a808cd5dee0cbd8afb5fedc18573394a75dd6542cb6aa9e91a9b3f32`。
- 双端实机：Peanuts QA 与 Eden Duo 均验证标记/取消、重启保持、放大拆分、独立点点击/独立状态、重新聚合、再次拆分；Peanuts 另验证切图/切楼层/筛选清理，Eden 另验证筛选/选图清理；两端游戏存档哈希不变。
- 已知未直接覆盖项：弹窗打开时宿主使用非缩放模态表格层，双指缩放被拦截；同点双宝箱 `ma10a_f02|1|5532` 真机、宿主写失败/坏键表、4× 极限性能未在本轮设备窗口构造。
- 实现细节：[P417 设计](docs/P417-DESIGN.md)、[P417 数据键](docs/P417-DATA-KEYS.md)。
- 原始结果：[P4.17 实现/实机报告](evidence/20261230-p417-map-features/REPORT.md)、[人工核验清单](evidence/20261230-p417-map-features/MANUAL-CHECKLIST.md)、[证据目录](evidence/20261230-p417-map-features/)。

## 9. 发布与资源说明

- GitHub 仓库：<https://github.com/DokiOnjouji/xb2-duo>；预发布：<https://github.com/DokiOnjouji/xb2-duo/releases/tag/0.01-rc>。
- `0.01-rc` 为预发布，只提供最新 P4.17 包；当前版本尚未达到稳定 Release 状态，不创建稳定 Release。回滚包不随此预发布提供。
- 本次沿用已验收候选的原始字节，不重新构建、不重新做设备安装。
- 资源源为项目维护者指定的 `xc2-local`（上游 `https://xenoblade2.cn/`）；仓库公开与 Release 发布按维护者指示执行，包内资源许可标记未因发布而自动变更。
