# 功能移植增量：详情相关条目→可点击 Metro 磁贴（2026-12-22 01:40）

## 用户目标上下文

Kazumi内容结构 + Windows Metro直角磁贴夜间自主推进。保留Switch默认色/交互，UI重构后继续未完成功能移植。

## 本次改动

之前`DetailActivity::loadSubjectRelations()`把相关条目拼成一块不可点击的多行Label。Kazumi源项目将每个关联作品作为可进入的条目；本轮补上这一功能缺口并符合tile语言：

- 每条相关作品一个独立`brls::Box`磁贴，ID `relation-<subjectId>`。
- 内容：accent色关系标签（续集/前传等）→ grow主标题（中文名优先）→ chevron右箭头。
- 直角raised填充、无圆角/无可见边框、整行可聚焦、HideHighlightBackground保持焦点轮廓清楚。
- 控制器A/触摸点击均`pushActivity(new DetailActivity(relatedItem))`；进入对应关联番剧详情。
- 最多仍展示9条，超出显示`+N`；API解析/数据模型不变。
- 点击打日志`Detail relation tile opened subject=<id>`；目标详情照旧`Detail opened subject-<id>`。
- 返回栈保留：从关联详情按B回原详情时，焦点恢复到刚才的`relation-960`磁贴；再按B回原详情列表，原有关闭/回退逻辑继续。

## 自动回归

新增fixture场景（复用subject950相关条目：960续集样本、961前传样本）：

1. 原详情相关条目加载仍日志`loaded 2 items`。
2. 真实聚焦`relation-960`并按A，日志确认`Detail relation tile opened subject=960`及`Detail opened subject-960`。
3. 新详情加载相关条目后按B，焦点仍回到`relation-960`。
4. 再按B退出原详情并继续原77项流程，不改变任何旧ID/优先级。

结果：

- Host单测：**100% passed**。
- Fixtures：`build-logs/v0.4/13/20261222-013800-485`
  - **79 PASS / 0 FAIL / mpv shutdown done / Texture errors: 0**（原77+可点击进入+PASS返回恢复焦点）。
- 新最终产物：

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| `build-switch/KazumiNX.nro` | 38,393,017 | `DF1E5C2B087BDC37452A288B8102165522292D38146297FDE22F6AE563C68CF4` |
| `build-switch/KazumiNX-fixtures.nro` | 36,156,601 | `436B1B18177795A697730F562F2D96F6D61A92ACAC6311675910ECFB94188C26` |
| `build-switch/KazumiNX-replay.nro` | 38,462,649 | `0B6580FC9A4E08AF93CEEB3CBAE47A0406C30FEE65BB7AEB47521C9B8BBBD0E9` |

## 部署状态（如实）

- MTP起初在自动轮开始时不可见；继续实现本增量后再次枚举发现`Nintendo Switch`。
- 执行`deploy_mtp.ps1`：日志先输出`delete old: KazumiNX.nro`，随后`CopyHere`长时间挂起，MTP设备从Windows消失；轮询5次未恢复。后台部署job已取消。
- **无法确认SD卡当前状态/哈希**：可能旧包已删但新包未复制完整。重新连接MTP后必须检查设备端文件；若缺失/大小不符请重新部署本地`DF1E…`包并回读SHA。不能声称已部署成功。
- 最终本地release未受影响，仍是上表`DF1E…`。
