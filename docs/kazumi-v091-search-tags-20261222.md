# KazumiNX 0.9.1：补全搜索题材标签并部署验证（2026-12-22 05:33）

## 自主推进内容

按持续目标继续功能移植。上一轮分组筛选只接入了原项目的7个标签（日常/原创/校园/搞笑/奇幻/恋爱/科幻）；对照Kazumi参考筛选页补全到其完整**15个题材标签**，均走Bangumi实际`tag`/`tag2`查询参数：

`日常、原创、校园、搞笑、奇幻、百合、恋爱、悬疑、热血、后宫、机战、轻改、偶像、治愈、异世界`

- UI仍为方形描边FilterChip，两行：8项+7项，使用已有横向空间不增加卡高；选中态Switch accent、取消/最多两项/第三项替换次标签/取消主标签提升次标签规则不变。
- 持久化仍写`searchPrefs.tag/tag2`字符串，老配置只含旧7项仍可加载；新15项由既有循环按索引映射。
- `Search filter summary`、reload/prefs、reset和实际搜索请求自动使用同一扩展数组，无需额外状态。
- 版本递增 **0.9.0→0.9.1**（同波PATCH，功能范围增补），CMake/NACP/About仍同一版本源，作者phoenixkawasaki。

## 验证

- Host单测：**100% passed**。
- Fixtures：`build-logs/v0.4/17/20261222-052853-758`
  - **80 PASS / 0 FAIL / mpv shutdown done / Texture errors: 0**
- 生成NACP：title=`KazumiNX`，author=`phoenixkawasaki`，version=`0.9.1`。

## 最终产物

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | **38,397,113** | **`C48D695F757A8EA62A2926A72B32AB0079DB9FA7791EB367EDFDB43584BFAEBA`** |
| `build-switch/KazumiNX-fixtures.nro` | 36,222,137 | `F364C3E48B627ECEF4E54D6D18168F0F460F54F445A4F7A399936231EB55BFF6` |
| `build-switch/KazumiNX-replay.nro` | 38,466,745 | `0BF197BE101F784661274D24A23101DC9A90833DEE9F18EEDBC2A65A410F4424` |

## MTP实际部署（免Enter成功）

MTP恢复可见后执行修复后的`scripts/deploy_mtp.ps1`（Windows PowerShell5.1，无人工输入）：

```
version=0.9.1
copying as KazumiNX-0.9.1.nro ...
OK: KazumiNX-0.9.1.nro 38397113 bytes
NACP: title=KazumiNX version=0.9.1 author=phoenixkawasaki
DEPLOY_EXIT=0
```

SD回读`KazumiNX-0.9.1.nro`：38,397,113B，SHA-256与本地release一致=`C48D695F…`。副本位于`build-logs/p17-v091-20261222/device-readback/KazumiNX-0.9.1.nro`。

SD当前保留旧`KazumiNX.nro`、`KazumiNX-0.9.0.nro`和最新`KazumiNX-0.9.1.nro`；启动/在Sphaira选择**0.9.1**条目即可。免覆盖版本化部署再次验证无需按Enter（0.9.0首测后第二次成功）。

## 视觉复核

- 最终 v0.9.1 在 Eden dark 实拍：`docs/kazumi-v091-20261222/search_filters_15_tags_dark.webp`。15个tags两行8+7完整显示，无截断/重叠；下方放送季度/周几组仍正常进入首屏。
