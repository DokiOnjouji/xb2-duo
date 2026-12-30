# P4.17 数据键说明（宝箱永久槽位 + 缩放宽键）

## 1. 宝箱键（沿用 P4.16 最终实现）

- 规范点位键：`<map_id>|<floor>|<point_id>`（`map_id=xm_map_key(map)`、`floor=xm_map_floor(map)`、`point_id=Xc2PointInfo.pid`）。
- 同点多宝箱完整身份：`<map_id>|<floor>|<point_id>|<entry_id>`；当前数据 801 点、802 个宝箱条目，唯一双宝箱点为
  `ma10a_f02|1|5532`（条目 1003/1004 实际目录 ID 为 11862/11863；目录与注册表使用真实 ID）。
- 永久槽位来自 `spec/chest-marks-v1.json`，运行时只读资源 `map-enhancement/chest-marks.bin`
  （magic `X2P4CHM1`，版本 1）；当前槽位 0..801。
- 持久位图：`chunk=slot/31`、`bit=slot%31`、共 67 块 31 位；flag 名 `xc2.chest.b0..b66`。
  值与槽位映射在 `.16`/`.17` 间完全一致。数据键是身份，位图值只保存“是否手动打开”。

## 2. 状态握手键

`xc2.chest.loaded`、`xc2.chest.saved`、`xc2.chest.index`、`xc2.chest.apply_chunk`、
`xc2.chest.value`、`xc2.chest.pending0..66`、`xc2.chest.popup.count`（当前弹窗中可见的宝箱表数）、
`xc2.chest.popup.slot/open`（当前弹窗首个可见宝箱表的诊断信息）；`xc2.chest.popup.index` 仅为
旧接口保留，恒为 0。Manifest 动作 `p416_chest_apply0..66`（`flag=xc2.chest.bN`、
`value=$xc2.chest.value`、`enabled_bind=xc2.chest.pendingN`）与 `enforce every_ms=16` 不变。
详见 [P416-DATA-KEYS.md](P416-DATA-KEYS.md)。

## 3. 缩放模式与离线布局键（P4.17 新增语义）

| 字段 | 值 | 说明 |
|---|---|---|
| `cluster_mode` / `zoom_bucket` | 0/1 | 0 聚合，1 拆分；“拆分到聚合”需先满足 `z ≤ 1.70`，“聚合到拆分”需 `z ≥ 1.80` |
| `grid` | 0/16 | 聚合时固定 16；拆分时无网格（输出 0） |
| `popup_grid` | 0/16 | 独立点弹窗=0；聚合弹窗=16 |
| `popup_pid` | -1 或离线 pid | 聚合弹窗=-1；拆分独立点弹窗=该点在离线数据中的 `pid` |
| `popup_cx/cy` | -1 或 0..15 | 仅聚合弹窗使用；拆分点弹窗=-1 |
| `recluster_count` | 整数 | 跨阈值/滞回重新计算次数（只读诊断，不持久化） |

- 模式由宿主 `@view_zoom:mapview` 对照当前模式按 1.80 / 1.70 两阈值判定；带内保持前一模式。
- 离线点位布局只在模式变化、地图/楼层/筛选变化、窗口宽度变化或宝箱状态变化触发渲染时计算；
  不按每个触摸帧扫描。
- 独立点由 `xm_map_point_filtered_ex` 枚举当前过滤下可见点，按离线坐标 `x/y` 与 `pid` 排列。
  离线坐标来自 `p1maps.bin`；不使用玩家位置、运行时坐标或任何游戏内存。
- 当可见点基础屏幕位置过近时，`xc2_independent_markers` 按 `pid` 升序依次选择 58 图像像素间距的
  固定格点偏移；偏移只是当前视图的显示位置，**不入键、不持久化、不改变离线坐标与身份**。
  渲染与命中共享该函数的输出。拆分模式由 48 逻辑像素最近命中选点，平分按 pid。
- 弹窗身份：聚合=`(cluster_mode=0,map,floor,popup_grid=16,popup_cx,popup_cy)`；拆分独立点=
  `(cluster_mode=1,map,floor,popup_pid)`。这两组字段在内容寻址地图键/提示键中分开，旧聚合弹窗不会
  复用给新独立点。跨阈值、切图、切楼层、筛选变化以及实际缩放变化都清空全部弹窗字段与滚动偏移；
  1.70–1.80 带内不改变分组，但真实缩放发生时仍清理旧弹窗。
- `xc2_p415_popup.c` 的表格布局：聚合用 `p415_layout_grid(map,16,cx,cy)`；独立点用
  `p415_layout_point(map,pid)`。两者使用同一过滤、条目排序、去重规则和九列/五列表格模块。
- 宝箱表每张只在固定列 4（表头“标记打开”）绘制一个纵向合并的数据单元格，命中函数共用
  `p415_chest_button_layout` 返回的矩形；不再有底部共享条或弹窗级 `popup_chest_idx` 选择状态。

## 4. 弹窗表格键（P4.17）

- 采集表：沿用 P4.15 九列，`类型独立表格`，一个采集类型一张表，列宽为等宽九列。
- 宝箱表：五列，比例 31/15/24/15/15；每行一个掉落物，数量来自条目 `qty`；技能、条件、标记打开为
  宝箱级合并字段，各只绘制一次。表头固定：`掉落物`、`数量`、`场景技能等级要求`、`出现条件`、`标记打开`。
- 无任何新资源文件或 schema 版本升级；`.16` 已保存的位图直接被 `.17` 读取。
