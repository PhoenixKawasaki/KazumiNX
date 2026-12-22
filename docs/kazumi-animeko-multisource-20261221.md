# Animeko 式多源弹幕接入与测试（2026-12-21）

## 对齐 Animeko 的具体规则

对照 `reference/Animeko` 实际代码（不仅 UI 上的 service id 枚举）：

- `AniDanmakuProvider.kt`：Ani 官方源，`GET https://api.animeko.org/v2/danmaku/episodes/{episodeId}/ani`，
  返回 `AniDanmakuPool(status, items)`；只用 Bangumi 精确 episodeId，不按标题猜。
- `AniDandanplayPoolSource.kt`：Ani 服务端缓存的弹弹play池，
  `GET /v2/danmaku/episodes/{episodeId}/dandanplay`，处理 READY/PENDING/UNMATCHED/UNAVAILABLE，
  每条带 `origin`（ANIMEKO/DANDANPLAY/BILIBILI/ACFUN/TUCAO/BAHA）。
- `AniDanmakuProvider.kt` 的匹配规则：请求 `GET /v2/subjects/{subjectId}` 取 Ani 分集，按 `type=MAIN`
  与真实 episodeId 精确匹配（OP/ED/SP 不能误当正片）。
- `DanmakuPoolConversion.kt`：按 origin 映射到对应服务；一个池里可以混合多个来源。
- `DanmakuTextConverter.kt`：客户端按目标文字做简繁转换（不假设某来源一定是什么字形），失败降级原文。
- `DanmakuLoaderImpl`：自动加载会收集所有 provider 的结果，单个源失败不影响其它源。

### 实测：Animeko 公开读接口当前实际可用资源

从 Windows host 直接请求（不带账号/JWT）：

| 请求 | 结果 |
|---|---|
| `GET https://api.animeko.org/v2/subjects/554779` | HTTP 200，16 条 episodes（含 MAIN/OP 等）；MAIN：ep1=1738535、ep2=1738536、ep3=1738537、ep4=1738538、ep5=1738539 |
| `GET /v2/danmaku/episodes/1738535/ani` | `READY` 130 条，origin 全部 ANIMEKO，简体样本「挑杆了」 |
| `GET /v2/danmaku/episodes/1738535/dandanplay` | `READY` 6716 条，origin DANDANPLAY（服务端聚合池，比中转单源 2737 条多） |
| `GET /v2/danmaku/episodes/1738539/ani` | `READY` 60 条，ANIMEKO |
| `GET /v2/danmaku/episodes/1738539/dandanplay` | `READY` 3565 条，DANDANPLAY |
| `/v2/danmaku/episodes/{id}/bilibili|baha|acfun|tucao|dandan` | 404；服务端没有按 origin 拆分的公开端点 |

结论：Animeko 当前客户端/参考代码里可直接用的资源是 **Animeko 官方弹幕池 + Ani 服务端聚合的弹弹play池**；
BILIBILI/BAHA/ACFUN/TUCAO 在当前参考树里是 pool item 的 `origin` 标签（服务端聚合可能返回），
并不是这份精简 reference 中可直接调用的独立客户端；本次解析层已接受全部 6 种 origin，服务端返回哪种都保留。

## KazumiNX 实现

### 新增 Animeko 源

`src/core/animeko_danmaku_parse.hpp/.cpp`（纯逻辑，host 可测）：

- `parseAnimekoSubjectEpisodesJson()`：解析 `episodeId/sort/ep/type/name/nameCn`。
- `pickAnimekoMainEpisodeId()`：仅 `type=MAIN`；优先 `ep` 精确等于请求集号，其次 `sort`；同号歧义返回 0。
- `parseAnimekoPoolJson()`：要求 `status=READY`；`playTime` 毫秒 → 秒、`color` 十进制 RGB、
  `location NORMAL/TOP/BOTTOM → 1/5/4`、`origin` 保留到 `DanmakuEntry.source`（小写）。
  PENDING/UNMATCHED/UNAVAILABLE 当作源失败，不阻塞其它源。

`src/core/animeko_danmaku_source.hpp/.cpp`（Switch/真网）：

- `matchByBgmId(bgmSubjectId, episode)`：GET `/v2/subjects/{id}` → 选 MAIN episodeId。
- `searchByTitle()`：不支持，明确报错；Animeko 规则是精确 episodeId，不做标题模糊匹配。
- `fetchComments()`：分别请求 `/ani` 与 `/dandanplay`，任一方成功都保留，合并成同一源结果；
  只有都为空才整体失败。

注册表（`src/core/danmaku_registry.cpp`）内置源顺序：

1. `弹弹play`（官方 API，有 `dandanplay.txt` 凭证才工作）
2. `弹弹play中转`（公共 danmu_api）
3. `Animeko`（官方 ANIMEKO 池 + 服务端聚合 DANDANPLAY 池）

保持 mode 1/2 的下标旧语义不变：1=优先弹弹play，2=优先中转源；默认 mode 0 = 合并全部可用源。

### 客户端简体转换

Ani 服务端池 `chConvert` 查询参数无效，实测 6716 条中 735 条命中繁体用字标记（例如「簽簽簽」）。
按 Animeko `DanmakuTextConverter` 思路在客户端转换：

- 新增 `third_party/opencc/LICENSE.txt`（Apache-2.0）与 `src/core/t2s_table.hpp`，
  数据来自 OpenCC `TSCharacters.txt`（opencc-python-reimplemented 0.1.7），4113 条传统字→简体字映射。
- 新增 `src/core/chinese_conversion.hpp/.cpp`：`toSimplifiedChinese()` 逐 UTF-8 字符转换，未命中原样保留。
  说明：本次是 TSCharacters 逐字映射，不含 OpenCC TW2SP 的 Taiwan 用词短语表（如 滑鼠/資料夾 的词形习惯），
  字形统一为简体，但方言用词可能仍保留。
- 注册表 `loadOne()` 对**所有源**的每条弹幕统一做本地转换；中转/官方仍同时携带 `chConvert=1`。
  真数据探针：Ani 官方池 130 条仅1条字形变化（如 塚→冢）；Ani 聚合 dandan 池 6716 条中 1398 条文本变化，
  例「簽簽簽→签签签」「簽！→签！」。

### 设置

`弹幕源：自动合并全部`（默认 mode0）会合并 弹弹play官方/中转/Animeko 所有可用源并去重；
`优先弹弹play`/`优先中转源` 保持旧行为。OSD 多源成功时显示 `合并·源名+源名(总条数)`，
`PlayerActivity` 记录 `Danmaku loaded source=... entries=... mode=...`。

## 验证

- 主机单测（`bash scripts/build_host.sh`）：**100% passed**，新增测试覆盖：
  - Animeko subject JSON 解析、MAIN 选择 OP 不选、ep 优先与 sort 兜底、重复正片集号歧义拒绝；
  - pool JSON 解析毫秒/颜色/位置/origin、PENDING 失败；
  - 合并模式三源去重排序、单源退化、优先源、chConvert=1 URL；
  - T2S `簽簽簽！這倆也是cp嗎→签签签！这俩也是cp吗`；DM84 集号归一化仍通过。
- 真数据 host 探针：`build-host/animeko_parse_probe` 解析实际 API 响应文件：
  - subject `ok=1 eps=16`，ep1→1738535 … ep5→1738539；
  - `ani ok=1 entries=130`；`dandanplay ok=1 entries=6716`。
- Switch 严格离线 fixtures 回放：新包 `build-logs/v0.4/05/20261221-095233-920`：
  77 PASS / 0 FAIL / mpv shutdown done / 纹理错误 0。
  （fixtures 的 fake HTTP 无 Animeko 映射，日志正常记录 `Animeko: unmapped offline request` 并继续，不影响其它源/UI。）
- 最终发布包：`build-switch/KazumiNX.nro`，**30,105,789 B**，
  SHA-256 `338CAA0338F6137169CA7DDF0611AC7C5B873A1CDA91357A012578521AB55017`。
  fixtures 包 27,861,181 B，SHA-256 `74D68297A2BA0246EE5A8D83CEC04B4B11F2C80264A2D8179A54B043E9C83B03`。
- **部署状态**：本次检查 `Shell.NameSpace(17)` 只有本机 C:\、D:\，Switch MTP 未连接，**新包尚未写入 Switch**；
  连接后运行 `scripts/deploy_mtp.ps1` 并读回 SHA-256。
- **未完成**：桌面 `LogonUI` 运行（Windows 锁屏），无法进行 Eden 真实 UI 播放到 EOF/弹幕 OSD 的交互实测；
  真机实际访问 `api.animeko.org` 的网络情况与新包运行情况待 MTP 部署后复测。若 Switch 无法直连该域名，
  后续可加代理/镜像配置或让中转代理 Ani 接口。
