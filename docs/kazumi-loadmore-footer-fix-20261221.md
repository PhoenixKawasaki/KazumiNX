# “加载更多”移回番剧卡片下方：布局修订与回归（2026-12-21 22:10）

## 1. 用户修订

用户明确：“加载更多的按钮应该在番剧卡片下面”。

上一版 `944F…` 把“加载更多”和“刷新”并排在热门番组标题行右侧。位置不合理：加载更多属于列表分页动作，应位于当前列表尾部，而不是页面标题工具区。

## 2. 落实结果

- 标题行右上只保留 **刷新** tonal pill。
- **加载更多**主色pill移出标题行，水平居中放在最后一行番剧海报卡之后。
- 两者仍使用同一个 `makeHeaderAction` 工厂与同一套尺寸/字体token：
  `headerActionWidth=100`、`height=32`、`radius=16`、`fontSize=15`、`icon=16`、`iconGap=4`。
  在1706×1066 Eden窗口中，新版刷新和加载更多实测均约133–136px宽、45px高；加载更多图形区（不含焦点环）宽约133px。
- 页脚按钮为原始主色实心，刷新仍为浅tonal，层级明确；点击加载更多时现有青绿色焦点环实测可见。
- `src/pages/main_activity.cpp::buildTrendingTab`：
  - `trendingHeading`只加入`refresh-trending`，嵌套默认焦点索引由2改为1；根默认焦点仍指向该标题行。
  - 新建固定宽度的`trending-load-more` primary按钮，取消其header横排用左边距`setMarginLeft(0)`。
  - 放进`loadMoreFooter = brls::Box(Axis::ROW)`，`alignItems=CENTER`、`justifyContent=CENTER`，上边距`spaceSm=8`、下边距`spaceMd=12`。
  - `loadMoreFooter`在`trendingListBox_`之后作为root子节点；`trendingMoreButton_`指向footer容器。隐藏footer时其中按钮与上下边距一起消失，不留空白。
  - 新追加的卡只加入`trendingListBox_`，所以footer自动留在**所有已加载卡之后**，不会夹在旧页与新页之间。
- 可见性/行为保持：
  - 初始和刷新、加载更多请求期间footer GONE；
  - 成功且`trendingHasMore_`时VISIBLE；
  - append失败且已有hasMore时恢复VISIBLE供重试；
  - 点击仍调用`refreshTrending(true)`并保留`Trending touch load more`日志；
  - LSB肩键快捷仍保留。
- `ui_material.hpp`注释更新为“refresh在标题行，load-more在grid下方”；不改token值，也未继续上轮仅提出的字体/强调色方案。

## 3. 实机模拟回归

### Host
- `build_host.sh`：**100% passed，0 failed**。

### Fixtures
- 构建：`build-switch/KazumiNX-fixtures.nro`
- SHA-256：`DA91EB27B3F0DECC799CAD8D805F1DD7577DD1FC938B521775B0D68510873FEE`
- 运行：`build-logs/v0.4/10/20261221-220711-060`
- 结果：**77 PASS / 0 FAIL / mpv shutdown done / Texture errors: 0**
- 更新`tests/ui_replay.cpp`：在聚焦`trending-load-more`前先将它的祖先ScrollingFrame滚到底部，使footer进入视口；确认焦点为footer内加载更多。
- 关键实测日志：
  - `Giving focus to brls::Box (id="trending-load-more")`
  - `PASS trending touch load more -> brls::Box (id="subject-972")`：追加后仍聚焦首个新增项。
  - `PASS trending load more -> …subject-972`：LSB追加路径仍有效。
  - `refresh-trending`仍为默认入口并执行成功。

## 4. 最终release实际Eden验证

用新正式包在Eden真实启动（非mockup）：

1. **顶部截图**：标题行右侧只有`刷新`，原先并排的`加载更多`已消失。
   `docs/loadmore-footer-fix-20261221/trending_top_refresh_only.png`
2. 通过方向键从标题行/标签逐行下移穿过海报网格，到达页脚：
   - 最后一行海报之后出现居中的蓝色`加载更多`，带焦点描边。
   - 截图像素中心x≈1002，内容区中心约x≈1002，确实居中。
   - 按钮与海报卡不是叠压：位于最后一行卡片下方独立footer区。
   `docs/loadmore-footer-fix-20261221/trending_bottom_load_more.png`
3. **实际按A加载更多**（不是fixtures，正式包+真实网络）：
   - 日志：`Trending touch load more`
   - `Trending load more offset=20 got=20 total=40`
   - 焦点转移到新页首个新增项（如`subject-616808`所在的新加载行）。
   - 新页追加后，`加载更多`仍在更新后的最后一行卡下，仍可见。
   - 截图为加载后的即刻状态，新卡封面部分灰色是图片异步加载中，并非布局错误。
   `docs/loadmore-footer-fix-20261221/trending_after_load_more.png`

测试后已停止Eden并恢复AppData备份、清除marker。

## 5. 最终构建与部署状态

| 产物 | 字节 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | 38,366,189 | `0F4B6A29BD467F8A293EA3171B0A32C3DBBA952C08CF9DFAB9DF3C28A9A7EB1E` |
| `build-switch/KazumiNX-fixtures.nro` | 36,125,677 | `DA91EB27B3F0DECC799CAD8D805F1DD7577DD1FC938B521775B0D68510873FEE` |
| `build-switch/KazumiNX-replay.nro` | 38,370,285 | `BB9B9CA2AEDAFDBB98405D549AF809ADEB5F250DF14EF261B3E5F827D3D4B165` |

- 上一版真机测试通过的是`944F…`，其中加载更多仍在标题行。
- 本次新包`0F4B…`已完成host/fixtures和Eden实际发布包＋真实网络验证。
- **本次检查时MTP当前未连接，所以`0F4B…`尚未部署到Switch SD卡。** 重新连接MTP后应再部署并做真机底部按钮/触控验证。
- 真机尚未验证新footer位置；Switch掌机触摸命中舒适度待复测。
