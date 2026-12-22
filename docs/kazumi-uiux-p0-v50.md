# Kazumi UI/UX 交互整改 v50：高优先级缺陷修复

对照上一轮审计的 7 个高优先级交互问题逐项修复（同一轮合并验证，未改变既有 ID/手柄与触摸回归）。

## 修复

1. **搜索页结果优先、筛选后置 + 条件摘要**
   - `buildSearchTab` 重新排序：搜索入口 → 筛选摘要 → 状态 → 结果网格 → 加载更多 → 「筛选条件」分组（排序/评分/年份/排名上下限/双星期/双标签/清空历史/恢复默认）→ 历史 → 热门词。
   - 新增 `searchFilterSummary_`（13px secondary）：默认「筛选：未设置（结果优先展示）」；任意筛选变化由 `saveSearchPreferences()` 同步刷新为「已选筛选：排序 热度 · 评分 7.0+ · ...」；日志 `Search filter summary: ...`。
   - 原先首屏要滚过 10 组筛选才看到结果，现在结果紧跟搜索与状态。
2. **长页面手柄导航滚动风险**
   - 搜索页、播放与弹幕设置页、运行日志页的 `ScrollingFrame` 改为 `CENTERED` 行为：焦点始终居中，方向键总是切换焦点并同步滚动（原先 NATURAL 在视口边缘只滚内容、焦点可能停住）。
   - 保留原回放中显式滚动定位的健壮性；筛选连续 DOWN 序列继续通过。
3. **破坏性操作二次确认**
   - 新增 `view/ui_dialogs.hpp::confirmDestructive(message, onConfirm, confirmLabel)`：Borealis `Dialog`，默认焦点固定在 **取消**（button1），确认在第二个按钮（button2）。
   - 接入：清空最近搜索、单条搜索历史删除、恢复默认筛选、恢复默认播放器设置。
   - 用户需明确右移再 A 才执行；B 可取消。日志仅在确认后输出。
4. **播放器快捷键提示更新**
   - `kPlayerHint` 改为两行并纳入全部当前快捷键：音量 ↑/↓、LT 透明、RT 静音、Start 速度、Back 字号；保留 A/X/Y/L・R/←→/L3/R3/B。
   - 原来的退出二次确认/恢复默认文案不变；OSD 布局回归通过。
5. **评论分页数量/焦点修复**
   - `renderSubjectComments` 不再硬截断 4 条：渲染当前已加载的全部评论；`total` 未加载完时仍显示「加载更多评论」。
   - 若焦点在评论区内，重渲染前先移到稳定 `fav-toggle`；重建后若仍有更多按钮则把焦点放回新 `comments-more`，不再直接丢回页面顶部；加载完（按钮消失）才回退 `fav-toggle`。
6. **主题重建后保留刚操作的控件焦点**
   - `rebuildForTheme(const std::string& focusId = "theme-toggle")`；主题切换传 `theme-toggle`，OLED 传 `oled-toggle`，强调色传 `accent-toggle`。
   - 重建后对目标祖先 `ScrollingFrame` 滚动到目标可见再 giveFocus；日志 `Theme UI rebuilt ... focus=...`。
   - 回放新增断言：OLED 开/关后焦点仍在 `oled-toggle`，强调色切换后仍在 `accent-toggle`。
7. **热门状态栏加载更多可发现性**
   - 状态栏文本从 `· L3 more` 改为 `· A/点此更多`；触摸/键盘点击同一动作；错误提示从「点『加载更多热门番剧』」（不存在的控件）改为「再次点状态栏重试」。
   - 原 L3 动作与 R3 回顶继续保留。

## 验证

- 主机单测：`build_host.sh` 通过（现有核心逻辑测试未回退；本轮改动以 UI 交互为主）。
- 回放新增/更新覆盖：
  - 搜索页重排后：程序滚动定位排序控件，仍完成排序→评分→年份→排名上下限→星期→双标签→重置→单条删除→清空历史全链路；
  - 4 个破坏性操作均验证 dialog button1（取消）→ RIGHT → button2（确认）→ A；
  - 主题重建焦点 3 处断言通过；
  - 评论加载更多在 loaded4/total4 后焦点回退 `fav-toggle`，B 正常返回；
  - `Search filter summary: none` → 逐级摘要 → `none` 的日志断言通过；
  - `Theme UI rebuilt ... focus=oled-toggle/accent-toggle` 日志验证；
  - `Trending touch load more`、L3 loadmore、R3 backtop 等旧回归继续通过。
- Eden fixtures：`build-logs/v0.4/02/20261220-144108-781/`，`mpv shutdown done`，`Navigation passed. Texture errors: 0`。
- Switch 发布包：`build-switch/KazumiNX.nro` 30,032,061 B，SHA-256
  `AC44A161F6C392EA3A9199507EF3994BD18540B5C6A327BE6C4E1BB0149AAC83`.
- MTP 本次检查未连接，本包尚未部署。

## 仍未解决（非本轮高优先级）

- 评论点赞/回复/评分吐槽/发评论；信息页 Tab。
- 播放器锁定、字幕/音轨、清晰度、真实媒体 skip 端到端、弹幕发送/搜索。
- 账号/网络代理/下载管理/规则管理/日志实时刷新自动滚动。
- 通用 Toast/Snackbar、完整图标/typography token/无障碍。
