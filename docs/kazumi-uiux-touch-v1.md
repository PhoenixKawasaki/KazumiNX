# Kazumi UI/UX 对齐 + 触摸支持 v1（2026-12-20）

目标：开始把 KazumiNX 的界面/交互向 Kazumi 的 Material 3 观感与操作习惯靠拢，并让 Switch 掌机触摸屏可用。本轮先清 v0.4 审查清单的 UI/UX P0 五项，同时落地触摸基线。

## 触摸支持

Borealis 只为自己的 `Button` / `Recycler` / `SidebarItem` / `ScrollingFrame` 安装手势识别器；我们的 Kazumi 风格卡片/chip 都是带 `registerClickAction`（仅手柄 A 键）的 `Box`，因此此前触摸点不动。

- 新增 `src/view/touch.hpp::enableTouchTap(View*)`：给自定义 Box 添加 `brls::TapGestureRecognizer(view)`；它会在触摸 END 时调用已有的 A click action，并伴随焦点/点击反馈。
- 已覆盖所有自定义可点控件：
  - 「我的」：主题切换、图片加速切换；`makeRowButton`（刷新、关于等带回调的行）。
  - 推荐/时间表/搜索/追番：海报卡 `makePosterCard`、横向列表卡 `makeBangumiCard`、搜索热门词 chip。
  - 详情页：收藏按钮、`makeChipButton` 生成的 源 chip / 线路 chip / 剧集 chip / 重新搜索。
- 列表滑动：各 Tab 和详情页内容均在 Borealis `ScrollingFrame` 内，自带 `ScrollGestureRecognizer` 已支持触摸拖拽滚动；父级滚动识别器会在拖动开始时中断子级 Tap，避免滑动误触打开卡片。
- 侧栏：Borealis `SidebarItem` 自带 Tap 手势，触摸切换 Tab。
- 播放器触摸（`PlayerActivity`）：
  - 单击屏幕：OSD 隐藏时唤出；显示时隐藏（点回视频画面）。Y 键总开关仍保留。
  - 水平滑动 ≥70px：按滑距相对于 1280 逻辑宽度换算，全屏约 120 秒，单次 ±60s 上限，执行 `seekBy` 并唤出 OSD。
  - 底部提示行更新为含 `R3 调试`。

## UI/UX P0 修正

1. **评分格式**：`main_activity.cpp` 新增 `ratingLabel`，用 `%.1f` 替代 `to_string().substr(0,3)`，修复 10 分显示 “10.”；0 分显示“暂无评分”。详情页头部评分也改为 `暂无评分`。海报卡/时间表共用。
2. **规则错误友好化**：新增 `source_selector::friendlySourceError()`，将 TCP timeout / SSL reset / HTTP 401·403 / 404 / 5xx 等映射为“网络超时，请检查网络或代理后重试”“源拒绝访问”等短句；原始错误只写日志。失败规则 chip 文案改为 `· 重试`；点击失败规则 chip 即重新检索该源（每源独立重试），状态栏提示“点上方该规则可重试”。
3. **播放器顶部 OSD 默认降噪**：默认 stats 行只显示 `弹幕：<源>(条数)`；`hwdec/codec/drop/time` 等技术参数移入 **R3（右摇杆按下，BUTTON_RSB）调试层**，再按恢复。标题 + 底部时间/进度条/按键提示保留；上一轮已删掉的顶部键位尾缀不回归。
4. **B 退出确认 + 续播**：
   - 播放器第一次按 B 不再直接退出：底部提示改为“再按一次 B 退出播放（进度会自动保存）”，2.5 秒内再按 B 才 `popActivity`。
   - `LocalStore` 新增 `resumePosition(bgmId,episode)` 与 `updateHistoryPosition(...)`；详情页取流成功时读取同番剧同集的 `positionSec` 写入 `PlayRequest.startPositionSec`，不再先清零历史。
   - `MpvCore::play(url, headers, startSec)` 通过 mpv `start` 选项从该位置起播（无续播写 `none`）。
   - `PlayerActivity::saveProgress` 在析构/退出时写回当前位置；`updateOsd` 每 250ms 记录进度，即使 OSD 隐藏也更新；看完或剩余 <5s 则清零，下次从片头。
5. **弹幕避让/淡化**：`DanmakuOverlay::draw` 增加 `bottomInset`、`alphaScale` 参数。底部 OSD 显示时：`VideoView` 传入 128px bottomInset，渲染前 `nvgScissor` 裁掉下半屏面板区域，底部固定弹幕上移到面板之上；整层透明度乘 0.55 淡化。OSD 隐藏时恢复全屏原样。
6. **主题色向 Kazumi 默认靠拢**：上游 `app_widget.dart` 默认 `Colors.green` seed。`theme.hpp` 新增 `accentColor()`（深色浅绿/浅色深绿），详情页选中 chip、播放器进度填充由旧蓝色改为绿色。保留深/浅/跟随系统三档与既有文本对比色。

## 涉及文件

新增 `src/view/touch.hpp`、`docs/kazumi-uiux-touch-v1.md`；修改 `src/pages/main_activity.cpp`、`src/pages/detail_activity.cpp`、`src/pages/player_activity.hpp/.cpp`、`src/view/danmaku_overlay.hpp/.cpp`、`src/view/video_view.hpp/.cpp`、`src/view/mpv_core.hpp/.cpp`、`src/view/theme.hpp`、`src/core/store.hpp/.cpp`、`src/core/source_selector.hpp/.cpp`、`tests/test_core.cpp`、`docs/v0.4-plan.md`。

## 验证

- 主机单测通过（新增 `friendlySourceError` 映射断言；`resumePosition` / `updateHistoryPosition` 同集匹配、跨集不串写、JSON 往返）。
- Switch 发布包交叉编译成功：`build-switch/KazumiNX.nro` 29,728,957 B，SHA-256 `29D8CAAFB1E75AD6B5B20D87DC8D9B881826127E08EA14E851B3DAA8011794DE`。
- Eden 离线 fixtures 回放通过：`build-logs/v0.4/02/20261220-021453-860/`，`PASS theme and poster grid`，自动选源仍选中 mgnacg，纹理错误 0。
- **未验证**：触摸交互（卡片/chip 点击、侧栏 Tab 点击、列表触摸滑动、播放器单击/滑动/双击 B/续播）尚未真机验收。尝试通过 CUA 在 Eden 窗口点击做冒烟测试，但 Eden 的 Computer Use 授权请求超时未获批准，因此未进行桌面输入操作；不能用回放结果推断触摸通过。新包尚未部署。

## 后续（下一批）

- 触摸真机验收；修复发现的手势冲突（例如横向滑动与未来进度条拖动）。
- 进度条拖动 seek（触摸/手柄）、倍速、空态视觉重试（联动 07）、网格列数自适应、封面淡入、详情简介/标签/角色。
- 更完整的 Kazumi Material 3 视觉：卡片圆角/间距/字体层级、空状态插画、底部提示条布局逐页对齐。
