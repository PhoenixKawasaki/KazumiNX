# 搜索 TCP timeout / 弹幕无匹配 / OSD 顶部键位 修复记录（2026-12-20）

> 后续修正（同日晚）：真机复测显示网页 HTML 搜索同样不可达，已对照官方 Kazumi 改用 BoringSSL ECH 直连 `api.bgm.tv` 的 POST 搜索，见 `docs/search-ech-followup.md`；本文第 1 节“HTML 优先”方案已由该修正取代，HTML 仅作最后回退。

## 1. 搜索 TCP timeout

### 原因
`BangumiApi::searchSubjects` 原来只 POST `https://api.bgm.tv/v0/search/subjects`。当前网络实测 `api.bgm.tv`、`next.bgm.tv` 的请求在 12s 内 `Connection timed out`；`https://api.kazumi.fyi/v0/search/subjects` 无上游签名返回 401。因此搜索必然 TCP timeout。

### 修复
`src/core/bangumi.cpp` 的 `searchSubjects` 改用可达的 **Bangumi 网页搜索**优先：
1. `GET https://bgm.tv/subject_search/<urlencoded-keyword>?cat=2`
2. 失败回退 `https://bangumi.tv/subject_search/...?cat=2`
3. 再失败才尝试官方 `api.bgm.tv` JSON API（超时降到 6s）

新增 `BangumiApi::parseSearchHtml`（host 单测覆盖）：从 `#browserItemList` 提取 `li#item_<subjectId>` 的条目 ID、中文名、原名 `<small class="grey">`、封面 `img[src]`（协议相对 `//` 补 https）、评分 `<small class="fade">`、排名 `span.rank`，并做 HTML 实体解码与标签剥离。网页搜索为空时返回空结果而非报错；结果按传入 `limit` 截断。

### 实测
当前网络 WSL 真网探针（`build-logs/rule-audit/live-probe-fixes-result.txt`）：
```
SEARCH ok=1 items=7 error=
  400602 | 葬送的芙莉莲 | 葬送のフリーレン | score=8.5 | rank=43
  515759 | 葬送的芙莉莲 第二季 | 葬送のフリーレン 第2期 | score=7.5 | rank=998
  459283 | 葬送的芙莉莲 ～●●的魔法～ | 葬送のフリーレン ～●●の魔法～ | score=6.8 | rank=3377
```
主机单测也覆盖：api.bgm.tv 返回 TCP timeout 时，HTML 路由先成功且不调用 API（0 次）。

## 2. 弹幕“无匹配”

### 原因
`api.dandanplay.net` 的 `/api/v2/...` 接口要求 `X-AppId` + `X-Timestamp` + `X-Signature`；当前网络无签名请求实测 **HTTP 403**（空 body）。仓库与模拟器 SD 均没有 `dandanplay.txt` 凭证，文档也一直标注“真机需注册 AppID（待配置）”。只有官方 `DandanplaySource` 一个源时，无凭证必然“无匹配”。

### 修复
新增第二弹幕源 **`DandanplayMirrorSource`（名称「弹弹play中转」）**，注册在官方源之后：
- 中转是兼容弹弹play接口的开源 `danmu_api` 公共服务，无需密钥：
  `GET /api/v2/search/anime?keyword=...` → 按归一化标题/续季规则选番 → `GET /api/v2/bangumi/{animeId}` 取剧集 → `GET /api/v2/comment/{episodeId}` 取弹幕 JSON。
- 默认地址 **`https://danmaku-api.152468.xyz`**。可在 SD 卡 `sdmc:/switch/KazumiNX/danmaku_api.txt` 第一行填自定义 `https://...` 地址覆盖（例如自建 danmu_api）。
- 标题选择复用 `source_selector` 的 `matchAnimeTitle`：精确优先、支持中文数字季号、拒绝续季/版本冲突。`danmu_api` 分季剧集集号常接着前季编（第二季第一集 `episodeNumber=29`），`pickMirrorEpisode` 按“正数集号出现顺序的第 N 个”选择，因此请求第 1 集仍能取到第二季第 1 话。
- 官方源仍在首位：配置了 `dandanplay.txt`（AppId/AppKey）时优先走官方；未配置时官方源直接返回“未配置 dandanplay.txt 凭证”不再浪费两次 403 请求。读取凭证时兼容 UTF-8 BOM。
- OSD 的弹幕源名成功时显示 `弹弹play中转(N条)`。

### 实测
同一真网探针：
```
DANMAKU_MATCH ok=1 episodeId=176170001 anime=葬送的芙莉莲 episode=第1话 冒险结束
DANMAKU_COMMENTS ok=1 count=7304 error=
DANMAKU_SEASON2 ok=1 episodeId=188860001 anime=葬送的芙莉莲 第二季 episode=第29话 那我们走吧
```
即第一季第 1 集命中 7304 条真实弹幕；第二季标题也能正确匹配到第二季（而不是第一季）。主机单测新增 `/search/anime`、`/bangumi/{id}` JSON 解析、base URL 覆盖、无凭证时不发签名头。

### 注意事项
- 该中转是第三方公共服务（danmu_api 开源项目的公共实例），可用性和限流（默认同一 IP 每分钟 3 次评论请求）不由本项目控制。失败时仍会显示“无匹配”，日志 `danmaku load failed:` 带出源错误；如需稳定可自建 danmu_api 并写 `danmaku_api.txt`，或配置 `dandanplay.txt` 走官方。
- 当前已验证 PC/WSL 真网可达；Switch 真机网络需部署后复测。

## 3. OSD 上半部分键位文案

`player_activity.cpp::updateOsd()` 顶部 OSD 的 stats 行原格式末尾带 `| [A]暂停 [X]弹幕 [Y]OSD [B]返回`，已删除。顶部保留标题、时间、hwdec/codec/drop、弹幕源与条数；底部面板的按键提示行保持原样。

## 验证汇总

- 主机单测 `wsl.exe --exec bash scripts/build_host.sh`：通过（含搜索 HTML 解析/回退与弹幕中转解析用例）。
- Switch 发布包：`build-switch/KazumiNX.nro`，29,728,957 B，SHA-256 `B012CCFBB4D1A198541084CBE4ED9CFB071145536421286FA2411B8FA7B775C6`。
- Eden 离线 fixtures 回放：`build-logs/v0.4/02/20261220-015105-636/` 通过，`PASS theme and poster grid`，自动选源仍选 mgnacg，纹理错误 0。
- 真网 host 探针证据：`build-logs/rule-audit/live-probe-fixes-result.txt`。
- **未做**：MTP 当前未检测到设备，新包尚未部署；Switch 真机上的搜索/弹幕/OSD 复测待 MTP 恢复后进行。
