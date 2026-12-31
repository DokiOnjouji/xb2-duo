# P4.18.26 搜索过滤与 101 条 hidden 数据审计

日期：2026-12-31（Asia/Hong_Kong）  
候选：`1.1.0-map-preview.26`  
机器报告：[verify-p418-search-filter.json](verify-p418-search-filter.json)（25/25 PASS）  
逐条清单：[hidden-rule-101.tsv](hidden-rule-101.tsv)（101 行数据）

## 1. 规则与数据源

| 项目 | 值 |
|---|---|
| 规则文件 | `xc2-local/guide-catalog.json` |
| 规则 SHA-256 | `8f98fe647f5e26adedbf941379be38704a12a334afd843b4bdd6754e650c75d8` |
| 本体 hidden | 93 |
| 伊拉 hidden | 8 |
| hidden 总数（ID 唯一） | **101** |
| 正常可见攻略 | 本体 139 + 伊拉 31 = 170 |
| 版本更新（不是 hidden，保持可见） | 16 |

`guide-catalog.json` 是唯一规则来源。运行时没有另存/复制 101 个 ID；搜索与详情统一查询由该规则生成的可见 `doc-index.bin`。

## 2. 可见集合闭合性

| 数据 | 数量 / 结果 |
|---|---:|
| P1 原始索引 `p1index.bin` SHA-256 `bc124ed4…707426` | 8,934 个唯一 ID |
| 可见 `doc-index.bin` SHA-256 `a6b4c985…703aeb` | 8,833 个唯一 ID |
| hidden ∩ `doc-index` | **0** |
| hidden ∩ P1 原始索引 | 101 |
| P1 原始索引 − `doc-index` | 101，且与 hidden 集合完全相同 |
| 用 `doc-index` 成员过滤后的结果 | 8,833；hidden 命中 **0**；全部可见 ID 保留 |

`p4d_entry_info()` 只查可见索引；索引不可用、ID 非法或不在索引时均返回 0。因此 `xm_doc_entry_visible()` 在搜索和详情边界都失败关闭，不会回退原始 P1。

## 3. 101 条逐项断言

机器报告中的 `per_hidden_assertions` 包含 101 条记录，每条逐一验证：

1. ID 存在于 P1 原始索引；
2. ID 不存在于可见 `doc-index`；
3. 用该条目的真实名称查询原始 P1 时能命中该 ID；
4. 同一查询经过可见成员过滤后不含该 ID；
5. 过滤后结果中 hidden 命中总数为 0。

结果：**101 / 101 PASS**（本体 93/93，伊拉 8/8）。完整 ID 与名称见 [hidden-rule-101.tsv](hidden-rule-101.tsv)。

## 4. 代表查询与入口计数

| 查询/范围 | 原始 P1 命中 | 过滤后 | hidden 命中 | 备注 |
|---|---:|---:|---:|---|
| 搜索全库 · 本体 | 7,972 | **7,879** | 0 | 移除本体 hidden 93；788 页 |
| 搜索全库 · 伊拉 | 962 | **954** | 0 | 移除伊拉 hidden 8；96 页 |
| 分类=攻略 · 本体 | 248 | **155** | 0 | 139 可见攻略 + 16 更新；16 页 |
| 分类=攻略 · 伊拉 | 39 | **31** | 0 | 31 可见攻略；4 页 |
| `首页` | 1（ID 1） | **0** | 0 | 重点 hidden，不可点击 |
| `珍稀种敌人` | 1（ID 4194） | **0** | 0 | 伊拉 hidden；界面输入 `zxzdr` 亦为 0 |
| `流程攻略` | 11 | **10** | 0 | 仅移除 hidden ID 3362；10 条可见章节保留 |
| `捉迷藏` | 1（ID 3226） | **1** | 0 | 可见任务，可打开详情 |
| `普通核心水晶` | 1 | **1** | 0 | 可见 ID 8564 保留 |

## 5. 分页完整遍历

使用 UI 每页 10 条，对过滤后的完整集合逐页遍历，验证总页数、末页长度、页集合完整/互斥/有序且 hidden 为 0：

| 范围 | 可见总数 | 页数 | 末页条数 | 结果 |
|---|---:|---:|---:|---|
| 搜索全库 · 本体 | 7,879 | 788 | 9 | PASS |
| 搜索全库 · 伊拉 | 954 | 96 | 4 | PASS |
| 攻略分类 · 本体 | 155 | 16 | 5 | PASS |
| 攻略分类 · 伊拉 | 31 | 4 | 1 | PASS |

`xm_search_page()` 先跳过不可见 ID，再分配 offset/limit 并计算过滤后的 total，因此 hidden 不会挤占页码，也不会形成空洞。

## 6. 入口静态审计结果

| 入口/派生路径 | 结论 |
|---|---|
| 资料首页搜索（`home_search_rect`） | PASS：经 `open_doc_search` 入 `SC_BOOK` |
| 搜索全库（`SC_BOOK` / `render_book`） | PASS：调用 `xm_search_page`，仅显示过滤 IDs |
| 本体/伊拉切换 | PASS：`book_edition` 传入结果与键盘查询；切换归零 offset |
| 攻略分类搜索 | PASS：`book_group` 传入同一搜索函数；分组计数也走同一函数 |
| 键盘实时预览 | PASS：使用 `sp->input` + 当前 edition/group 调 `xm_search_page`；预览不响应行点击 |
| 结果分页/滑动 | PASS：`tap_book` 与 `do_swipe` 都使用过滤后的 total；offset 在过滤后的集合上推进 |
| 结果详情 | PASS：点行前重新查询过滤结果；`open_detail` 入口再有共享可见性守卫 |
| 地图弹窗到详情 | PASS：`open_detail_from_map` 先校验共享谓词，再写目标状态和调用详情 |
| 其他原始 P1 查询 | PASS：native/src 内 `p1_query_init/set_text/next` 仅位于 `xm_search_page`；无第二套旁路 |

静态审计同时确认：所有 `open_detail()` 路径最终都落在这个唯一详情入口；搜索、键盘预览、分类计数和详情守卫共用 `xm_doc_entry_visible()`。

## 7. 实机对应结果

| 验证 | Peanuts 0.2.3 | Eden Duo 1.4.2 |
|---|---|---|
| 搜索全库首屏 | [7879 条/788 页](peanuts/shots/r26-02-search-all-empty.png) | [7879 条/788 页](eden/shots/re26-18-search-all-empty.png) |
| `shouye` 键盘预览 0 | [截图](peanuts/shots/r26-03-keyboard-shouye-zero.png) | [截图](eden/shots/re26-19-keyboard-shouye-zero.png) |
| `shouye` 结果 0 | [截图](peanuts/shots/r26-04-search-shouye-zero.png) | [截图](eden/shots/re26-20-search-shouye-zero.png) |
| `zxzdr` 键盘预览 0 | [截图](peanuts/shots/r26-20-keyboard-zxzdr-zero.png) | [截图](eden/shots/re26-36-keyboard-zxzdr-zero.png) |
| `zxzdr` 结果 0 | [截图](peanuts/shots/r26-21-search-zxzdr-zero.png) | [截图](eden/shots/re26-37-search-zxzdr-zero.png) |
| `lcgl` 结果 10 条 | [截图](peanuts/shots/r26-12-search-lcgl.png) | [截图](eden/shots/re26-28-search-lcgl.png) |
| `zmc` 结果 1 条 | [截图](peanuts/shots/r26-06-search-zmc.png) | [截图](eden/shots/re26-22-search-zmc.png) |
| 攻略分类第 2/16 页 | [截图](peanuts/shots/r26-16-guide-group-page2.png) | [截图](eden/shots/re26-32-guide-group-page2.png) |

Peanuts 与 Eden 的 `zmc`、`lcgl`、第 2/16 页分别完成了“结果→打开详情→返回后截图”；8 组前后 PNG SHA-256 全部相等，见 [search-return-checks.json](search-return-checks.json)。其中 `lcgl` 的 10 条结果均为可见“流程攻略/第一章…最终章”，不含隐藏“流程攻略”。

## 8. 本轮修复边界

- `.25` 已有搜索路径全部经过滤，本轮实机结果也保持正确。
- 本轮新增/强化的边界是：`open_detail()` 与 `open_detail_from_map()` 在改动状态前强制共享可见性检查；搜索与详情使用同一谓词。
- 不改 `doc-index.bin`、`salvage-tables.bin`、地图核心、宝箱标记或三级导航。
- 最终门禁与安装记录：[verify-p418-search-filter.json](verify-p418-search-filter.json)、[install-verification.json](install-verification.json)。
