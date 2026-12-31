# 验收证据索引

本目录保存已提交到发布仓库的验收报告、原始日志摘录、设备截图和构建/门禁记录。报告中的相对链接以其所在目录为基准。发布包本身不进入 Git，见仓库根目录的 `SHA256SUMS.txt` 与 `0.0.2-rc` 预发布资产（既有 `0.01-rc` 保留）。

## P4.18.26（当前预发布）

### 1. P4.18.26 搜索表面审计与修复验证

目录：[20261231-p418-p26-search-surface-audit/](20261231-p418-p26-search-surface-audit/)

- [最终验收报告](20261231-p418-p26-search-surface-audit/REPORT.md)
- [修改报告](20261231-p418-p26-search-surface-audit/CHANGES.md)
- [101 条 hidden 过滤数据审计](20261231-p418-p26-search-surface-audit/FILTER-AUDIT.md)
- [101 条规则来源 ID/名称](20261231-p418-p26-search-surface-audit/hidden-rule-101.tsv)
- [人工核验清单](20261231-p418-p26-search-surface-audit/MANUAL-CHECKLIST.md)
- [搜索结果/返回截图哈希对照](20261231-p418-p26-search-surface-audit/search-return-checks.json)
- [双构建记录](20261231-p418-p26-search-surface-audit/build/dual-build.json)
- [最终门禁](20261231-p418-p26-search-surface-audit/verify-p418-search-filter.json)：`verify_p4.py` 44/44、`verify_p418_changes.py` 38/38、`verify_p418_search_filter.py` 25/25
- [Test-first 记录](20261231-p418-p26-search-surface-audit/preimplementation-verify.json)：修改产品代码前 22/24，两项失败由 `.26` 的共享可见性谓词与详情兜底修复
- Peanuts [本轮 `.25→.26` 安装与资料页检查](20261231-p418-p26-search-surface-audit/peanuts/raw/metadata-after-tests.txt) 与 Eden [对应检查](20261231-p418-p26-search-surface-audit/eden/raw/metadata-after-tests.txt)

重点事实：`doc-index` 8,833 条、P1 8,934 条，隐藏规则为本体 93 + 伊拉 8 = 101。P1 减 `doc-index` 恰等于这 101 条；101/101 逐条断言通过；`shouye`、`zxzdr` 为 0，正常 `zmc`/`lcgl` 可搜索、打开并返回。

### 2. P4.18.26 双端导入验收（正式 Peanuts → Eden）

目录：[20261231-p418-p26-device-import-acceptance/](20261231-p418-p26-device-import-acceptance/)

- [最终验收报告](20261231-p418-p26-device-import-acceptance/REPORT.md)
- [人工验收清单](20261231-p418-p26-device-import-acceptance/MANUAL-CHECKLIST.md)
- [安装状态与模块/资源/存档完整性](20261231-p418-p26-device-import-acceptance/install-verification.json)
- [101 条 hidden 检查清单](20261231-p418-p26-device-import-acceptance/hidden-rule-101.tsv)
- [本轮搜索门禁](20261231-p418-p26-device-import-acceptance/verify-p418-search-filter.json)
- [返回/重导截图哈希对照](20261231-p418-p26-device-import-acceptance/search-return-checks.json)
- Peanuts：[操作日志](20261231-p418-p26-device-import-acceptance/peanuts/actions.jsonl)、[截图](20261231-p418-p26-device-import-acceptance/peanuts/shots/)、[原始状态/日志](20261231-p418-p26-device-import-acceptance/peanuts/raw/)
- Eden：[操作日志](20261231-p418-p26-device-import-acceptance/eden/actions.jsonl)、[截图](20261231-p418-p26-device-import-acceptance/eden/shots/)、[原始状态/日志](20261231-p418-p26-device-import-acceptance/eden/raw/)
- [最终设备状态](20261231-p418-p26-device-import-acceptance/raw/device-state-final.txt)

本轮设备已经是上一轮留下的 `.26`，因此是幂等重导验收：Peanuts 官方控制接口返回 `ok=true`、`changed=false`；Eden 正常 UI 重导后仍为单个 `.26` 附加项。最终 Peanuts 无进程残留，Eden 正常退出模拟回到 `MainActivity`。

## 既有历史证据

### P4.17 地图与宝箱基线

目录：[20261230-p417-map-features/](20261230-p417-map-features/)

- [P4.17 实现与实机报告](20261230-p417-map-features/REPORT.md)
- [P4.17 人工核验清单](20261230-p417-map-features/MANUAL-CHECKLIST.md)
- [P4.17 证据 SHA-256](20261230-p417-map-features/SHA256SUMS.txt)
- [P4.17 构建门禁记录](20261230-p417-map-features/build/)

P4.17 的原始验收宿主为 **Peanuts QA 0.2.2.1** 与 Eden Duo 1.4.2。P4.18.25/P4.18.24 的验收宿主为正式 **Peanuts 0.2.3** 与 Eden Duo 1.4.2。回滚包、大小与 SHA-256 见 [INSTALL.md](../INSTALL.md) 和 [RELEASE-PAGE.md](../RELEASE-PAGE.md)。

## 校验与边界

- `.26` 当前包：40,109,810 B，SHA-256 `07088f960fcee7f3ccb6928dbf2ca86b4afd70f26df6c5d321611a9c4860fa11`；包内模块 237,832 B，SHA-256 `36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf`。
- `.25`、`.24`、`.17` 仅作为回滚元数据和操作文档保留；不随 `.26` 的预发布资产提供。
- 证据目录中的图像、日志和状态是历史验收记录，不包含在 `.dsmod.zip` 中；`release_usable:false` 的包内资源标记保持原始验收字节。
