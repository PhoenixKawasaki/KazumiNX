# Kazumi 风格 UI/UX 重构 v2（2026-12-20）

目标：按源项目 Kazumi（Material 3）的视觉层级重构 KazumiNX；色卡直接取自 Switch/Borealis 的浅色/深色主题令牌；保留原手柄按键、焦点顺序、ID 与回放行为，并继续支持触摸。

## 色卡（Switch 浅/深主题）

`src/view/theme.hpp` 改为从 Borealis 内置 Switch 主题令牌取色：

| Token | Light | Dark | 用途 |
|---|---|---|---|
| `brls/background` | `#EBEBEB` | `#2D2D2D` | 页面底色 |
| `brls/text` | `#2D2D2D` | `#FFFFFF` | 主文字 |
| `brls/header/subtitle` | `#8C8C8C` | `#A3A3A3` | 次级说明 |
| `brls/accent` | `#314FEB` | `#00FFCC` | 主操作/选中/进度 |
| `surfaceRaised` | `#FFFFFF` | `#444444` | 卡片、设置行 |
| `surface` | `#F8F8F8` | `#3A3A3A` | 次级卡片 |
| `surfaceMuted` | `#E0E0E0` | `#323232` | 占位/弱化底 |
| `outline` | `#CCCCCC` | `#585858` | 1px 卡片描边 |

- 暗色 accent 为亮青，选中态文字用 `onAccentColor()`（深墨绿/白），避免白字压亮青。
- 选中 chip、进度条、收藏按钮均使用同一 accent；上一轮的绿色 seed 色不再使用。

## 版式与组件重构（对齐 Kazumi 页面语言）

- 每个栏目新增 30px 页标题：热门番组 / 每日放送 / 搜索番剧 / 追番与历史 / 我的；状态说明降为 15px 次级色。
- `makeRowButton` → Material 3 ListTile 观感：16px 圆角、1px outline、13/18 padding、左侧标题+副标题两行、右侧 `›` 箭头；仍保留原 click action 与触摸 Tap。
- `makeBangumiCard` → 16px 圆角卡片、60×84 封面（8px 圆角）、19px 标题 + 14px 说明 + 右侧箭头，保留 `subject-<id>`。
- `makePosterCard` → 16px 圆角、近白/深灰抬升面 + 1px outline；封面 154×205（10px 圆角）；标题/评分沿用；热门、搜索、追番网格由 4 列改为 **5 列**（Kazumi 中等屏宽同样为 5/6 列；5×186px 适配 1280-224 侧栏）。
- 搜索：搜索入口改为「搜索番剧」主 ListTile（副标题说明按 A/轻触打开键盘）；新增「热门搜索」小标题，热门词改为 20px 圆角 pill + outline。
- 详情：头部卡片 18px 圆角/20px padding/1px outline，封面 108×150、12px 圆角；标题 28px，元信息 15px，无评分显示「暂无评分」；操作/规则/线路/剧集 chip 统一 20px 圆角 pill；剧集行不再显示裸播放 URL，只显示剧集标题（更接近 Kazumi 的选集列表）。
- 我的：页标题「我的」；主题、图片加速为 16px 圆角设置卡片，当前值（跟随系统/深色/浅色、直连/镜像/ECH）以小号次级文字置于按钮上方；关于/退出/重启列表项使用统一 ListTile。
- 播放器：进度填充使用 `brls/accent`（Switch 主题色）；其余 OSD 深色蒙层保留以保证视频上可读。

## 焦点光标 / 圆角统一（本轮用户反馈）

Borealis 的焦点高亮框圆角由 `View::highlightCornerRadius` 控制，默认取 `brls/highlight/corner_radius = 6`，之前与卡片圆角不一致。现在所有自定义可点控件同时设置 **`setHighlightCornerRadius(同 setCornerRadius)`**：

- 设置行/列表卡/海报卡：16px（圆角光标与卡片外轮廓完全贴合）
- 搜索与详情规则/线路/剧集/热门词 pill：20px
- 非交互装饰（详情头卡 18、封面内圆角 8/10/12、进度条 3）不参与焦点光标。
- 侧栏/SidebarItem 仍使用 Borealis 自带高亮，不改。

## 按键交互保持

- 原有 `BUTTON_A/B/NAV/LB/RB` 动作与焦点顺序未改：`tab-0..4`、`theme-toggle`、`image-accel`、`subject-<id>` 等 ID 不变；回放序列（20 次肩键、推荐 902→905、主题重建、关闭触摸/返回）全部继续通过。
- 触摸 Tap 仍通过 `enableTouchTap` 绑定到同一 click action；播放器单击 OSD / 横滑 seek / 双击 B / R3 调试保持。
- 主题重建仍由 `MainActivity::rebuildForTheme` 在切换后立即重画（现在用新色卡重建）。

## 验证

- 主机单测通过。
- Switch 发布包交叉编译：`build-switch/KazumiNX.nro` 29,728,957 B，SHA-256 `961902F238FFA0F744988449C37025EDD80432AE31BAE4BB23D0D0BE64D6016A`。
- Eden 离线 fixtures 最后回放 `build-logs/v0.4/02/20261220-023555-785` 通过：`AutoSearch selected rule=mgnacg`、`Theme mode 2` → `Theme UI rebuilt mode=2 tab=4`、`PASS theme and poster grid`，纹理错误 0。
- 尚未真机视觉验收：色卡深浅对比、5 列布局在掌机 720p 的观感、焦点光标圆角与触摸需上机确认。
