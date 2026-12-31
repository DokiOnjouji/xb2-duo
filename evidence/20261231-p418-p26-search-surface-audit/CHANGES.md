# P4.18.26 修改报告：统一搜索/详情 hidden 可见性边界

日期：2026-12-31（Asia/Hong_Kong）  
版本：`1.1.0-map-preview.26`（基于 `.25` 搜索 hidden 过滤实现）  
范围：全部资料搜索入口及搜索派生详情入口；无地图核心/索引数据策略变更。

## 审计结论

`.25` 的 `xm_search_page()` 已经只遍历文档可见 ID，资料首页搜索、搜索全库、本体/伊拉切换、攻略分类、键盘实时预览、分组计数和翻页均走该函数。本轮没有发现一条在现有 UI 中能把 hidden 结果重新显示出来的搜索入口。

但详情边界原先只依赖搜索列表先过滤：`open_detail()` 本身没有可见性校验，`open_detail_from_map()` 还会在调用它之前写入 `doc_target_id`。也就是说，只要另一个调用者传入 hidden ID，就会打开/污染详情状态，搜索边界的不变量没有在详情层闭环。本轮将同一可见性规则同时应用到搜索与详情，并以静态断言锁定调用路径。

## 修复方式

**单一规则来源，不复制 hidden 名单。**

- [xc2_model.c](../../native/src/xc2_model.c#L878) 将原 `static xm_search_entry_visible()` 提升为共享的 `xm_doc_entry_visible(int id)`：仅当 ID 存在于当前可见 `doc-index.bin` 时返回 1。`p4d_entry_info()` 在索引不可用或 ID 无效时返回 0，因此失败关闭。
- [xc2_model.h](../../native/src/xc2_model.h#L127) 导出该共享谓词；`xm_search_page()` 仍逐条跳过不可见 ID，并在过滤后计算 `total`/offset。
- [xc2_model.c](../../native/src/xc2_model.c#L889) `xm_search_page()` 使用共享谓词；原始 P1 查询遍历仍只存在于此函数。
- [xc2_p1.c](../../native/src/xc2_p1.c#L914) `open_detail()` 在读取/写入详情状态前执行 `if (!xm_doc_entry_visible(id)) return;`。
- [xc2_p1.c](../../native/src/xc2_p1.c#L2152) `open_detail_from_map()` 在写入 `doc_target_id` 和调用 `open_detail()` 之前执行同一校验，拒绝后不留下陈旧目标状态。
- 可见资料行为不变：`open_detail()` 对 `doc-index` 中正常记录继续使用原详情逻辑；`open_detail_from_map()` 的来源弹窗返回链保持原实现。

## 静态路径审计

| 入口/环节 | 路径与结果 |
|---|---|
| 资料首页搜索 | `home_search_rect` → `open_doc_search` → `SC_BOOK` → `xm_search_page` |
| 搜索全库 | `SC_BOOK` 的 `render_book` 和提交后的查询均走 `xm_search_page` |
| 本体/伊拉切换 | `book_edition` 传入结果/键盘查询；切换 edition 将 `book_off` 归零 |
| 攻略分类 | 分类选择写入 `book_group` 并将 offset 归零；分类计数、结果、预览同用 `xm_search_page` |
| 键盘实时预览 | `render_keyboard` 用 `sp->input`、`book_edition`、`book_group` 调 `xm_search_page`；预览不可点击 |
| 搜索结果分页/滑动 | `render_book` 行与页码、`tap_book` 点行/下页、`do_swipe` 都用过滤后的 IDs/总数 |
| 返回 | 搜索行经唯一 `open_detail` push 详情；顶部返回 `pop_screen` 回到原 `SC_BOOK` 状态 |
| 详情入口 | `open_detail` 与 `open_detail_from_map` 均在状态变更前校验共享可见性谓词 |
| 其他 C 查询路径 | 全 native/src 的 `p1_query_init/set_text/next` 遍历仅位于 `xm_search_page`；无第二套原始查询绕过 |

上述断言已加入 [verify_p418_search_filter.py](../../tests/verify_p418_search_filter.py#L318)，并由 [verify_p418_changes.py](../../tests/verify_p418_changes.py#L300) 再次检查共享守卫。

## 101 条数据与分页断言

- `guide-catalog.json`：本体 hidden 93 + 伊拉 hidden 8 = 101。
- P1 原始 8,934；可见 `doc-index` 8,833；hidden ∩ `doc-index` = 0；`P1 − doc-index` 恰等于 101。
- 对 101 条规则逐条断言“在 P1 中 / 不在 doc-index / 原始名称查询命中 / 过滤后不含该 ID / 过滤后无任何 hidden”；结果 **101/101**。
- 分页按 UI 每页 10 条完整遍历：本体全库 7879/788 页（末页9）、伊拉全库 954/96 页（末页4）、本体攻略 155/16 页（末页5）、伊拉攻略 31/4 页（末页1）；页集合完整、互斥、有序且无 hidden。
- 代表查询：`首页` 原始1（ID 1）→0；`珍稀种敌人` 原始1（ID 4194）→0；`流程攻略` 原始11→10（仅移除 ID 3362，保留可见攻略）；`捉迷藏` 1→1（ID 3226）；`普通核心水晶` 1→1（ID 8564）。
- 详细结果见 [FILTER-AUDIT.md](FILTER-AUDIT.md)、[verify-p418-search-filter.json](verify-p418-search-filter.json) 和 [hidden-rule-101.tsv](hidden-rule-101.tsv)。

## Test-first 记录

改产品代码前，加强后的门禁运行在 `.25` 数据上：

- [preimplementation-verify.json](preimplementation-verify.json)：**22/24**。
- 两项失败分别为“共享可见性谓词尚未导出”和“`open_detail()` 尚无可见性守卫”；101 条逐项数据断言、代表查询和全部分页遍历当时已通过。
- 独立静态复核随后又指出 `open_detail_from_map()` 的先写状态问题，新增对应静态断言并修复；最终门禁连同该断言为 **25/25**。

## 版本升位与双构建

- 候选：`0100F3400332C000-XC2JP-1.1.0-map-preview.26.dsmod.zip`
- ZIP：40,109,810 B；SHA-256 `07088f960fcee7f3ccb6928dbf2ca86b4afd70f26df6c5d321611a9c4860fa11`
- 模块：237,832 B；SHA-256 `36ae0d8b31be16d77b04ac00086da08fbc0cbdad8c5fcadab23cd12e070331cf`
- A/B 两次独立 Windows 构建的 ZIP 与模块逐字节一致；A 发布。
- 构建产物 SHA-256：`doc-index.bin` `a6b4c985…703aeb`、`salvage-tables.bin` `22fc9f8d…b85230`，可见数据内容未变。

最终门禁：`verify_p4.py` **44/44**、`verify_p418_changes.py` **38/38**、`verify_p418_search_filter.py` **25/25**。记录见 [dual-build.json](build/dual-build.json)、[source-delta.json](build/source-delta.json)、[verify-p4.json](verify-p4.json)、[verify-p418-changes.json](verify-p418-changes.json)、[verify-p418-search-filter.json](verify-p418-search-filter.json)。

## 本版修改文件

- 原生：`native/src/xc2_model.c`、`native/src/xc2_model.h`、`native/src/xc2_p1.c`
- 测试：`tests/verify_p418_search_filter.py`、`tests/verify_p418_changes.py`、`tests/verify_p4.py`
- 版本/构建元数据：`targets.json`、`tools/build.py`、`tools/build_windows.py`、`tools/p4_source_pack.py`、`tools/p43_docs_index.py`、`tools/p418_q5_audit.py`
- 未修改：地图核心/地图解包与三级导航、宝箱标记逻辑、`doc-index.bin`/`salvage-tables.bin` 的过滤策略或成员。

设备验证与最终结果见 [REPORT.md](REPORT.md) 和 [MANUAL-CHECKLIST.md](MANUAL-CHECKLIST.md)。
