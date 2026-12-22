# Animeko 源码参考笔记（海报加载 / 数据源与规则 / 播放链路）

> 调研日期：2026-12-13。
> 源码：`reference/Animeko/`（github.com/open-ani/animeko `main` 分支 tarball，49 MB，经 `ghfast.top` 反代下载；`gh-proxy.org` 同路径限速约 80 KB/s 被放弃）。
> 协议：AGPLv3 —— 只做设计参考，不拷贝代码进 KazumiNX。
> 本文所有行号/路径以 2026-12-13 抓取的 main 快照为准。

Animeko（曾用名 Ani）是 Kotlin/Compose Multiplatform 三端（Android/桌面/iOS，另含 TV 变体）追番软件。顶层模块：`app`（UI+业务）、`datasource`（数据源）、`danmaku`（弹幕）、`torrent`（BT）、`utils`、`client`（OpenAPI 生成的官方服务器客户端）。官方有一套自建后端（ani-api-server，本仓库不含）。

---

## 1. 海报/封面加载

### 结论
- 图片库是 **Sketch**（panpf/sketch，Compose Multiplatform 图片加载库）+ zoomimage（图片缩放查看），**不是 Coil**。
- 封面 URL 来自 Bangumi 的 CDN（`lain.bgm.tv/pic/cover/...`），由 Ani 官方服务器随条目数据原样下发，客户端**原样加载，没有任何域名重写/镜像/代理/ECH/DNS 处理**。
- 境内可达性不靠图片层的网络魔法，靠两点：`bgm.tv/lain.bgm.tv` 本身境内可直连；自家 API 服务器可控并支持多服务器列表重试（见下）。
- 图片请求走 App 共享的 Ktor `ScopedHttpClient`（ANI UA、全局代理设置对图片同样生效），带内存 LRU + 磁盘 download cache + 缩略图/高清图两级显示。

### 关键文件
| 内容 | 路径 |
| --- | --- |
| Sketch 依赖声明 | `reference/Animeko/app/shared/ui-foundation/build.gradle.kts`（`sketch-compose-core` / `sketch-http-core` / `sketch-svg` / `zoomimage-compose-sketch4-core`） |
| 全局 Sketch 实例 + AsyncImage 组件 | `reference/Animeko/app/shared/ui-foundation/src/commonMain/kotlin/ui/foundation/AsyncImage.kt` |
| 图片客户端注入（App 级） | `reference/Animeko/app/shared/src/commonMain/kotlin/ui/main/AniApp.kt`（L94 `imageLoaderClient = httpClientProvider.get(ScopedHttpClientUserAgent.ANI)`，L149 `LocalSketch provides rememberAniSketchInstance(...)`） |
| Bangumi 直连（个别场景） | `reference/Animeko/app/shared/app-data/src/commonMain/kotlin/data/network/EpisodeService.kt`（L173 `BGM_API_BASE_URL = "https://api.bgm.tv"`） |
| 条目封面字段 | `imageLarge`（Ani 服务器下发，如 `https://lain.bgm.tv/pic/cover/l/44/7d/467461_HHw4K.jpg`，见 `ui-exploration/.../TrendingSubjectsCarousel.kt` 预览数据） |
| 多服务器列表重试 | `reference/Animeko/app/shared/app-data/src/commonMain/kotlin/domain/foundation/ScopedHttpClientFeature.kt`（L246-289 `ServerListFeature`） |

### 代码摘录：加载器配置（AsyncImage.kt L488-521）
```kotlin
internal fun createDefaultSketch(
    context: PlatformContext, client: ScopedHttpClient, cacheDirectory: Path? = null,
): Sketch = Sketch.Builder(context).apply {
    componentLoaderEnabled(false)                      // 编译期固定组件，不反射
    memoryCache(LruMemoryCache(IMAGE_MEMORY_CACHE_SIZE))
    downloadCacheOptions(DiskCache.Options(directory = cacheDirectory?.resolve("download"), maxSize = IMAGE_DOWNLOAD_CACHE_SIZE))
    resultCacheOptions(DiskCache.Options(directory = cacheDirectory?.resolve("result")))
    globalImageOptions(ImageOptions {
        downloadCachePolicy(CachePolicy.ENABLED)
        memoryCachePolicy(CachePolicy.ENABLED)
        // Result cache 重编码变换后图片，画质受损；原始字节放 download cache
        resultCachePolicy(CachePolicy.DISABLED)
        crossfade(!currentPlatform().isIos())
    })
    addComponents {
        add(ScopedHttpClientHttpUriFetcherFactory(ScopedHttpClientHttpStack(client))) // 图片走共享 Ktor 客户端
        supportSvg()
    }
}.build()
```

另有一个值得抄的 UI 细节（AsyncImage.kt L123-146）：`AsyncImage(model, ..., thumbnailModel = ...)` —— 列表缩略图内存里已有解码结果就立即显示，高清图加载完成后无缝替换，从列表进详情页不出现空白。

### 多服务器粘性重试（ScopedHttpClientFeature.kt L246-289）
```kotlin
val ServerListFeature = ScopedHttpClientFeatureKey<ServerListFeatureConfig>("ServerList")
data class ServerListFeatureConfig(val aniServerRules: AniServerRule?) {
    data class AniServerRule(val hostMatches: Set<String>) // 命中 host 即替换为真实服务器地址
}
// ServerListFeatureHandler: HttpSend 拦截，按服务器列表依次重试，
// SelectionState(signature, index) 粘性记住上次成功的服务器下标
```
Ani 客户端把官方 API 地址写成占位 host `MAGIC_ANI_SERVER`，发送阶段替换成服务器列表中的真实地址，失败逐个重试并记住成功的那个。

---

## 2. 数据源/规则组织（最核心的参考）

### 结论
Animeko 的"番剧源"= **内置编译的工厂 + 用户本地实例（可序列化 JSON 配置）+ 订阅式远程分发** 三层，全是**声明式配置（JSON），不是可执行脚本**；匹配与选集是客户端纯算法。"能否做成内置规则的播放器"——Animeko 本身就是证明：它出厂即自带两个远程订阅 + 多个内置源，零用户配置可用。

### 2.1 三种形态

**a) 内置编译进包**（`reference/Animeko/datasource/`）
| 源 | 文件 | 要点 |
| --- | --- | --- |
| Mikan | `datasource/bt/mikan/src/commonMain/kotlin/MikanMediaSource.kt` | `BASE_URL = "https://mikanani.me"`，RSS + 站点索引搜索，Bangumi↔Mikan subjectId 映射带缓存 |
| **Mikan CN** | 同上（L58-94） | `ID = "mikan-mikanime-tv"`, `BASE_URL = "https://mikanime.tv"` —— **同一实现类指到境内可达镜像域名，作为独立数据源实例共存** |
| Dmhy（动漫花园） | `datasource/bt/dmhy/` | RSS/HTML 解析 + dataset-tools |
| Jellyfin / Emby / Ikaros | `datasource/jellyfin/`、`datasource/ikaros/` | 自建媒体库 |

注册方式：`META-INF/services`（java ServiceLoader SPI）+ `MediaSourceFactory` 工厂；管理入口在 `reference/Animeko/app/shared/app-data/src/commonMain/kotlin/domain/media/fetch/MediaSourceManager.kt`（L249-259 工厂列表）。

**b) 用户本地添加的通用配置型数据源**（参数是可序列化 JSON，存于 `MediaSourceConfig.serializedArguments`）
| 源 | 配置结构 | 文件 |
| --- | --- | --- |
| `SelectorMediaSource`（CSS 选择器源） | `SelectorSearchConfig`：搜索 URL、条目/线路格式（CSS Selector 或 JSONPath 多种实现）、播放页视频正则、UA/Referer、自动匹配层 | `reference/Animeko/app/shared/app-data/src/commonMain/kotlin/domain/mediasource/web/SelectorSearchConfig.kt` |
| `JsonApiMediaSource`（JSON 接口源） | `JsonApiSearchConfig`：三阶段请求模板（搜索/剧集列表/播放地址签发，`{var}` 变量代入）+ JSONPath | `.../domain/mediasource/jsonapi/JsonApiSearchConfig.kt` |
| `RssMediaSource` | RSS 订阅 URL | `.../domain/mediasource/rss/RssMediaSource.kt` |

**c) 订阅（远程分发，直接回答"内置规则"形态）**
- 订阅文件格式 `SubscriptionUpdateData`：`{schemaVersion, name, description, websiteUrl, iconUrl, mediaSources: [{factoryId, version, arguments(JSON), id, tags}]}`（`.../domain/mediasource/subscription/SubscriptionUpdateData.kt`；`.../codec/ExportedMediaSourceData.kt`）。
- **出厂默认订阅**（`.../data/repository/media/MediaSourceSubscriptionRepository.kt` L80-92）：
  ```kotlin
  val Default = MediaSourceSubscriptionsSaveData(listOf(
      MediaSourceSubscription(url = "https://sub.creamycake.org/v1/bt1.json"),  // BT 源包
      MediaSourceSubscription(url = "https://sub.creamycake.org/v1/css1.json"), // 网页源包
  ), version = 1)
  ```
  即官方在自有域名上托管静态 JSON，客户端定期（默认 1h 周期）拉取 diff 应用。
- **下载链路 = 直连 → 官方服务器代理回退**（`.../domain/mediasource/subscription/MediaSourceSubscriptionRequester.kt` L52-77）：
  ```kotlin
  // 首先直连
  try { return client.use { get(subscription.url).decode() } } catch (...) { collect(e) }
  // 失败则尝试代理服务
  return api { proxy(subscription.url).response.decode() }   // Ani 服务器代为拉取该 URL
  ```
- 兼容性纪律（文档 `docs/contributing/code/media-source.md`）：订阅文件被第三方托管、已发布客户端无法同步升级，所以**只做兼容改动——只增可选字段、不改名不改型、`ignoreUnknownKeys`、不兼容改动必须提升 `schemaVersion` 让旧客户端提示升级而不是解析炸掉**。

### 2.2 匹配与选集（客户端纯算法，`MediaSelector`）

文档：`docs/contributing/code/media-framework.md`、`docs/contributing/code/media/media-selector.md`、`docs/contributing/code/media/media-source.md`。

- 查询请求 `MediaFetchRequest`（`datasource/api/src/commonMain/kotlin/source/MediaFetchRequest.kt`）携带条目名/ID/全部剧集/当前集提示/`fallbackSearchKeywords`（带季度标记的别名、系列关系推出的基础名）。
- 数据源两层能力：**浏览**（`searchSubjects`/`browseSubject`/`createMedia`，只"列出来"，用户手动选）+ **自动匹配**（`fetch`，搜索→名称过滤→集号解析→返回带准确 `episodeRange` 的 `Media`）。`mediaId` 要求任何路径下同一集稳定相同。
- 集号匹配三层：`ep`（季内序号）/`sort`（系列内序号）/**季内序号**（拆分季：`sort - max(季首sort,1) + 1`，按页面编号方式判断接受哪种，规则见 media-selector.md"拆分季"一节，有 1134 行实采回归数据）。
- 排序优先级（稳定排序）：排除 → 播放器兼容 → 本地缓存最前/用户偏好类型 → 下载代价 → **数据源阶级 tier**（`tier` + `channelTiers`，数值越小越优）→ 发布时间新 → 名称相似度。
- 自动选择状态机（`MediaAutoSelector.select`）：
  | 阶段 | 允许选择 |
  | --- | --- |
  | 0–5s | tier 0 精确匹配（快速选择） |
  | 5–15s | 所有 tier 的精确匹配 |
  | 15s 起 | 精确优先，无则允许模糊匹配 |
  播放失败换源复用同一路径（截止时间缩为 1s）。
- 自动匹配关键字链：主名→日文名→别名→回退关键字，搜索缓存（TTL 2h）按关键词记忆"哪个词搜到过"，下次把有效词排前——站点搜索框子串匹配不认"第二季/剧场版"等标记词时，默认只取名字首词（`searchUseOnlyFirstWord`）。

---

## 3. 播放器链路

### 结论
播放器抽象独立成库 **mediamp**（org.openani.mediamp，Apache 2.0，独立仓库）：UI 只见 `@Composable expect fun VideoPlayer(player: MediampPlayer, modifier)`；平台 actual 为 Android=ExoPlayer(+libass 字幕)、桌面=**mpv**（macOS Intel 退 VLC）、iOS=AVKit。视频地址按 `Media.download` 类型分发到不同 resolver；弹幕为多源 + 自研 Compose 渲染引擎。

### 关键文件与模式
| 内容 | 路径 |
| --- | --- |
| VideoPlayer expect/actual | `app/shared/video-player/src/commonMain/kotlin/ui/VideoPlayer.kt`、`desktopMain/kotlin/ui/VideoPlayer.desktop.kt` |
| mpv 选项统一封装 | `app/shared/video-player/src/commonMain/kotlin/player/MpvPlayerOptions.kt`（`expect fun MediampPlayer.applyMpvOptions(options: Map<String,String>)`、`installMpvExtraSubtitles`）；桌面实现在 `desktopMain/kotlin/player/` |
| 缓冲策略 | `commonMain/kotlin/player/PlayerBufferPolicy.kt` |
| 播放器脚手架（表面/手势/控制条/侧栏分离） | `commonMain/kotlin/ui/VideoScaffold.kt` + `ui/gesture/`、`ui/progress/`、`ui/top/` |
| 视频地址解析器（桌面 WebView） | `app-data/src/desktopMain/kotlin/domain/media/resolver/DesktopWebMediaResolver.kt`（JCEF 加载播放页、拦截请求、套用 WebVideoMatcher） |
| WebView 匹配接口 | `datasource/api/src/commonMain/kotlin/matcher/WebVideoMatcher.kt` |
| API 签发播放地址 | `datasource/api/src/commonMain/kotlin/matcher/ApiVideoResolver.kt` |
| 弹幕提供者接口/匹配 | `danmaku/api/src/commonMain/kotlin/provider/`（`DanmakuMatcher`、`DanmakuSplitSeasonMatcher`） |
| 弹弹play 直连 | `danmaku/dandanplay/src/commonMain/kotlin/DandanplayDanmakuProvider.kt` |
| 弹幕渲染引擎（Compose 自研） | `danmaku/ui/src/commonMain/kotlin/`（`DanmakuHost`/`DanmakuTrack`/`FloatingDanmakuTrack`/`FixedDanmakuTrack`/`FrameTimeSmoother`） |
| 弹幕源选择 UI（dandanplay/bilibili/baha 多源） | `app/shared/ui-episode/src/commonMain/kotlin/ui/episode/danmaku/DanmakuSources.kt` |

### 视频地址解析的三条路径
1. **直链/HLS**：`HttpStreamingFile`，带上 `Media.properties` 里的 UA/Referer。
2. **网页视频（WebView）**：`WebVideoMatcher`（L20-36）——数据源实现该接口，播放时打开 WebView 加载播放页，逐个拦截网络请求，matcher 返回三态：
   ```kotlin
   fun interface WebVideoMatcher {
       sealed class MatchResult {
           data class Matched(val video: WebVideo) : MatchResult()  // m3u8Url + headers
           data object Continue : MatchResult()
           data object LoadPage : MatchResult()
       }
       fun match(url: String, context: WebVideoMatcherContext): MatchResult
       fun patchConfig(config: WebViewConfig): WebViewConfig   // cookies / 统一 UA
   }
   ```
   Selector 源默认 matcher 就是 `SelectorSearchConfig.MatchVideoConfig` 里的正则（`matchNestedUrl` / `matchVideoUrl`，识别 m3u8/mp4 等）。UA 全程一致（HTTP 请求、解验证码浏览器、WebView、播放器）以便沿用 `cf_clearance` 等会话。
3. **API 签发**：JsonApi 源的 `ResourceLocation.WebVideo(apiParameters != null)`，播放时由 `ApiVideoMediaResolver` 找到同 id 源当场签发短时效地址，不开 WebView；签发的 URL 不写进 `Media`（时效性），同集 60s 内换线路不重复请求。

### 弹幕
- 源：Ani 官方弹幕服务器（服务端把剧集映射到弹弹play 并返回过滤后的弹幕池，带 ETag/304 与 PENDING/UNMATCHED 状态机，`client/src/commonMain/gen/.../DanmakuAniApi.kt`）+ 客户端直连弹弹play（`DandanplayDanmakuProvider`）+ bilibili/Baha 源；多源在 UI 里可切换/合并。
- 匹配：`DanmakuSplitSeasonMatcher` 与选源的拆分季规则同一套（弹弹把拆分季合成一部从 1 编号，宁可匹配不到也不选错集）。
- 渲染：轨道模型（浮动/固定轨道 + 防重叠 + `FrameTimeSmoother`），三端共享，仅"文字布局→位图"一个函数平台 actual（Android `Bitmap.createBitmap` / Skiko `Surface.makeRasterN32Premul`）。

### 对 Switch 播放器（borealis + mpv）可借鉴的模式
1. **播放器表面与控制层分离**（`VideoScaffold`）：borealis 里做 `PlayerView`（mpv 渲染面）+ 独立 `PlayerOverlay` 组合（手势/进度条/顶栏/侧栏），切集/换源时 overlay 状态可保留。
2. **mpv 选项集中在一处**：仿 `MpvPlayerOptions` 做一个 `MpvOptions` 表（buffer、hwdec、cache 等）+ `PlayerBufferPolicy`（按直播/点播/本地分档），避免散落硬编码。
3. **自动选择状态机直接可抄**：tier 阶级 + "5s tier0 快速选择 / 15s 全 tier / 之后模糊匹配"三段截止 + 播放失败换源复用同一路径——纯算法，翻译成 C++ 很直接。
4. **集号匹配的 ep/sort/季内序号三层规则**（含 `episodeRange` 为 null 视为不匹配、OVA 豁免等），是我们 rule_engine 匹配质量的现成设计文档。
5. **弹幕轨道模型 + "仅位图转换平台分叉"**：Switch 端可以用 libmdk/自绘，轨道调度与防重叠逻辑平台无关，值得整段参考。

---

## 4. 与上游 Kazumi 的设计差异（一句话级）

- **Kazumi**：规则 = 独立仓库 KazumiRules 的 **JSON"站点解析规则"**（XPATH 或 API 请求模板+JSONPath，见 `reference/Kazumi/lib/plugins/api_rule_config.dart`），运行时从 GitHub raw 拉取，镜像三路兜底（`lib/request/config/api_endpoints.dart`：raw.githubusercontent → gh-proxy.org → ghfast.top → `raw.gitcode.com/gh_mirrors/ka/KazumiRules`），另有一个自建 Bangumi 镜像后端 `api.kazumi.fyi`；播放页视频靠 WebView 提取，匹配主要靠人。
- **Animeko**：源 = **配置型数据源（JSON）+ 官方域名静态订阅分发 + 官方服务器代理回退下载 + 客户端纯算法选源**（tier/关键字链/拆分季/验证码会话），并给境内站点做镜像域名双实例（mikanime.tv）。
- 一句话对比：**Kazumi 把"规则"做成社区仓库文件 + 客户端镜像兜底；Animeko 把"源"做成官方订阅服务 + 服务端代理 + 严格版本兼容协议 + 更重的匹配算法**。Animeko 对"发行渠道不可控"这件事的工程化程度明显更深。

---

## 对我们内置规则播放器（AnimekoNX 方向）的三条可落地建议

1. **"内置规则 = 出厂订阅快照 + 运行时镜像更新"双保险。**
   照抄 Animeko 的分层：规则仍是可序列化 JSON（沿用 KazumiRules 格式，我们 rule_engine.cpp 已兼容），但把当前 KazumiRules 仓库内容在**编译期打进 .nro**（embedded assets / C 数组）作为默认规则集——首次启动零网络即可用，解决"境内 raw 不可达、用户又导入不了"的根本问题；运行时仍按现有镜像链（ghfast.top / gitcode，同 Kazumi `api_endpoints.dart`）定期刷新，刷新成功才覆盖内置版本，失败静默回退。版本上引入 Animeko 式的 `schemaVersion` + 未知字段忽略纪律，规则升级不炸旧包。

2. **网络层学 Animeko 的"直连 → 回退"与"多地址粘性重试"，不做客户端网络魔法。**
   Animeko 全仓库没有 ECH/DoH/DNS 处理——它的境内可靠性全部来自：①直连失败后走官方服务器代理接口（`MediaSourceSubscriptionRequesterImpl` 两段式）；②境内镜像域名做成独立数据源实例（MikanCN=mikanime.tv）；③API 多服务器列表 + 粘性记住成功服务器（`ServerListFeature`）。Switch 端没有自有服务器，可以把①的"官方代理"替换为 gh-proxy/ghfast 反代、把③实现为每个关键域名（bgm API、规则仓库、弹幕 API）一个可配置地址池。封面（`lain.bgm.tv` 境内直连可达）不必上 wsrv.nl 重写，保留现有镜像档给 bilibili 系域名即可，但值得补齐 Animeko 的**磁盘 download cache + 缩略图/高清两级显示**（列表不空白、省流量）。

3. **把选源/选集算法从规则文件里拆出来，做成纯 C++ 算法层。**
   Animeko 最重要的架构启示：数据源只负责"列出候选 + 给准确 `episodeRange`"，**匹配与选择全部是客户端纯算法**（可测试、可回放）。建议给 rule_engine.cpp 增加：tier 字段（规则质量分级）+ 三段自动选择状态机（5s/15s/兜底）+ ep/sort/季内序号三层集号匹配（Animeko `docs/contributing/code/media/media-selector.md` 拆分季一节可直接当规格书）+ 播放失败自动换源复用同一路径。这比"规则写得更花"对体验的提升大得多。

---

## 附：本次获取记录

- 确认仓库：`open-ani/animeko`（默认分支 `main`，AGPLv3）。
- `github.com` 直连 404（未达）；`gh-proxy.org` tarball 限速 ~80 KB/s，560s 仅 45MB 后超时放弃。
- `ghfast.top` 全量 tarball 49,005,049 B / 6.4s（~7.7 MB/s）成功；`tar -xzf ... --strip-components=1` 解入 `reference/Animeko/`（解包时 bsdtar 报若干 "empty or unreadable filename"，为 PAX 头条目，内容完整）。
- 未改动 `src/`、`tests/`、`scripts/`、`build-*`；未运行 Eden。
