# Kazumi UI/UX 对齐差距清单（2026-12-20 v2 重构后）

> 2026-12-20 已完成：v1~v49 逐项 P0/P1 记录见 `docs/v0.4-plan.md`；v50 高优先级交互整改：搜索页结果优先+筛选摘要、搜索/设置/日志滚动改为 CENTERED、4 个破坏性操作 Dialog 二次确认、播放器快捷键提示补全、评论分页数量与焦点修复、主题重建保留当次控件焦点、热门状态栏 A/点此更多 文案（`docs/kazumi-uiux-p0-v50.md`）。本清单其余 P0/P1 子项仍待做。
>
> 2026-12-20 v51 中低优先级第一批：弹幕源优先源失败自动回退、音量方向键长按重复、跳过片头/片尾 OSD 提示、日志页状态行/导出行数反馈/自动滚动底部、评论显示评分、历史删除 close 图标（`docs/kazumi-uiux-p0-v51.md`）。后续中低项仍待做。
>
> 2026-12-20 v52：主机测试 + 最严格 Feature05 Eden 回放通过（20 shoulder/theme/封面错误）；新增 Material You 4dp spacing + 大圆角 shape tokens 并应用主 UI 行/列表卡/海报卡/设置/日志操作行，颜色继续使用 Switch 深浅主题令牌（`docs/kazumi-uiux-p0-v52.md`）。未做动态取色/截图diff/真机触摸注入。
>
> 2026-12-20 v53 实测 bug 修复：视频播放期间抑制 Switch 空闲降亮度（媒体播放状态 + 周期用户活跃上报兜底）、触摸滑动后切手柄焦点不再跳过部分可见的第一行（Borealis ScrollingFrame 偏上候选判定 + Eden 部分可见行回归）（`docs/kazumi-uiux-p0-v53.md`）。
>
> 2026-12-20 v54：按 Switch 真机反馈回退 Material You 大圆角：RowButton/设置行/海报卡恢复16、封面恢复10、日志行恢复14，对应 cursor/highlight 圆角一并恢复；保留 4dp spacing 与 Switch 色卡（`docs/kazumi-uiux-p0-v54.md`）。
>
> 2026-12-20 P0 交互止血已完成并做真实网络/真实番剧实测：我的页滚动与分组纠正、详情/日志行高单位修复、OLED 真纯黑与强调色统一（含焦点边框）、详情选集前置/动态简介/返回状态恢复、播放器偏好保留/44px 进度热区/中文 OSD/播放失败提示、日志页 UAF 消除，以及 `TaskWorker` 3 线程与 deko3d 命令缓冲扩容。最终包 `D9EEDB1E...`，主机单测 + 严格 fixtures 回放（77 PASS / 纹理 0）+ 真实网络《学生会也有洞！》`cyfz` 实流播放通过；仍存在部分真实源 TLS 不可播（需手动换源）与触摸/真机边界未验收。详见 `docs/kazumi-p0-fix-20261220.md`。下表为 P0 整改前的差距快照，未逐项回写。
>
> 2026-12-21 真机反馈修复：DM84 倒序集号导致「点5播7」已按标题编号归一化修复；播放结束 `keep-open=yes`/OSD/回调竞态与退出队列加固；默认弹幕源改为自动合并全部可用源去重并请求简体输出（`chConvert=1`）。新包 `8B0B1088...`，主机单测 + fixtures 77 PASS 通过，待重新连接 MTP 部署与真机复测。详见 `docs/kazumi-real-feedback-fix-20261221.md`。
>
> 2026-12-21 Animeko 式多源接入：新增无需账号的 Animeko 官方源（`/ani` + 服务端聚合 `/dandanplay`，按 subject→MAIN episodeId 精确匹配、保留 origin），注册顺序保持旧弹幕源模式兼容；OpenCC TSCharacters 本地繁转简覆盖全部源。新包 `338CAA03...`，主机单测/真实 API 解析探针/fixtures 77 PASS 通过；MTP 未连接未部署、桌面锁屏未做真网 UI 交互。详见 `docs/kazumi-animeko-multisource-20261221.md`。
>
> 2026-12-21 10:09–10:26 真实番剧 Eden 细测（最终包 338CAA03… + `tests/live_audit.cpp` 无 mock）：DM84 点5→ep5 修复证实（fallback Fantuan 第05集）；cyfz 真实播放到 EOF 附近不再闪退；合并弹幕真实加载6887条。仍存：自动源可能选中 TLS 不可播源且失败不自动换源（P0）、DM84静态取流失败等待13.5–30s（P0）、DM84自动检索偶发8s超时（P1）、弹幕首包10–12s、退出被后台取流拖延、真机运行中日志页读0字节且ANSI原样显示。详见 `docs/kazumi-emulator-audit-20261221.md`。
>
> 2026-12-21 10:46–11:28 P0-P1修复：自动失败换源(Fantuan→blbl→cyfz真实自动播放)、DM84标记动态源自动跳过不再3×10s、弹幕并行+2s稳定预取(有效源首包6.52s，坏候选不发请求)、解析退出取消检查、日志去ANSI、顶部OSD弹幕避让、EOF「播放完毕」不再「已暂停」。最终包 `40656CB1…` 30,171,357 B；host单测100%，真实LiveAudit run7 exit0，fixtures77 PASS；MTP未连接未部署。详见 `docs/kazumi-p0-p1-fix-20261221.md`。
>
> 2026-12-21 下午 紧凑色卡与缺字修复：A1–A3、B1–B5、C1–C4全部正式紧凑化（A4重新搜索/加载更多评论按要求保持大胶囊）；新tokens详见 `docs/kazumi-ui-compact-glyph-fix-20261221.md`。方框X不是编码错误而是CJK字体缺emoji/装饰符号glyph：UI `更多 ▸→更多 >`、`回到热门 ↺→回到热门`、去☆；弹幕在简繁转换后 `sanitizeDanmakuText` 去非BMP emoji/象形符号/变体选择符，真实合并6888→6881条，原包“到此一游☒”在最终包恢复“到此一游”。最终包 `B87E452A…` host 100%/fixtures77 PASS；MTP未连接未部署；紧凑chip约37px未外扩透明触摸热区仍待真机验收。
>
> 2026-12-21 14:47后 Noto Emoji fallback：复用 wiliwili 自带 Noto Emoji Bold v2.001 单色字库到romfs，启动注册到中文/regular/default NanoVG fallback；真实最终包第1集“到此一游😁”显示单色笑脸（不再方框、也不再删除）。`emoji_glyph_coverage`按cmap保留覆盖字符、过滤最新U+1FAEA与▸↺等非覆盖符号；字体失败自动降级净化。wiliwili已内置且配置`USER_EMOJI_PATH`，常见emoji已有处理；其v2.001同样不覆盖U+1FAEA/装饰符号。最终包 `54C9BC6F…` 31,057,553 B，host100%/fixtures77 PASS含`Emoji font loaded=1`；MTP未连接未部署。详见 `docs/kazumi-emoji-font-fallback-20261221.md`。
>
> 2026-12-21 晚 彩色emoji弹幕MVP：新增Noto Color Emoji v2.055 SVG→48px RGBA sprite atlas(1442单码点,1920×1776)+alpha silhouette shadow atlas；`ColorEmojiAtlas`加载，`danmaku_overlay`混合文字/彩色sprite测量与绘制。真实最终包第1集“到此一游😁”显示彩色黄脸，普通UI仍单色Noto fallback；仅单码点，无ZWJ/肤色/旗帜序列shaping。最终包`7991A4EF…`33,947,277 B，host100%/fixtures77 PASS含Color emoji atlas loaded=1；MTP未连接未部署；两RGBA atlas约26MiB需真机内存验收。详见 `docs/kazumi-color-emoji-20261221.md`。
>
> 2026-12-21 16:30 全局Label彩色emoji：Borealis通用`ColorEmojiText`混合测量/绘制/wrap接入`Label`（单行/左中右/截断省略/多行/滚动动画/原生Button），VS16↔文本呈现表区隔©™❤等；纯文本原路径不变。Eden fixtures专门验收页8组真实Label截图全通过；滚动动画连续移动；fixtures77 PASS、host100%；正式包真实启动UI正常。最终release`AB4FBA41…`33,951,373 B（仅+4096B）；MTP未连接未部署；仍只有单码点+VS，ZWJ/肤色/旗帜/keycap序列未shaping，真实Switch内存未验。详见 `docs/kazumi-global-color-emoji-20261221.md`。
>
> 2026-12-21 17:22 复合序列补完整：Noto v2.055 GSUB→atlas新增2563条规范肤色/国旗/ZWJ/keycap/tag序列，全部映射3984使用cell；ColorEmojiText trie最长匹配、VS16/15呈现由共享解析器统一Label+弹幕；danmaku sanitizer保留合法整段复合序列，半分辨率shadow。Eden Label/真实DanmakuOverlay合成验收显示完整单个彩色图案，fixtures77/host100；最终release`D38E54DF…`38,362,093 B，fixtures88176569…。MTP未连接未部署；真机大纹理46.45MB RGBA及速度待验；仍仅Noto v2.055收录范围，编辑光标/mpv字幕未接。详见 `docs/kazumi-composite-emoji-20261221.md`。
>
> 2026-12-21 17:52 硬件受限烟雾：Eden Handheld/CPU Accurate/GPU ACCURATE/asyncGPU off/Res1X +进程4逻辑CPU affinity与BelowNormal。最终fixtures77 PASS/0FAIL/纹理0，时长169.2s≈基线169.3s；峰值宿主WS4516MiB、Private5710MiB、总CPU97s≈0.56核均值。GUI底部确认ACCURATE HANDHELD，受限下Emoji Lab60FPS瞬时正常。未降GPU频、无硬内存限制，非Switch等价性能验收。测试后配置/AppData/release恢复。详见 `docs/kazumi-hardware-limited-test-20261221.md`。
>
> 2026-12-21 21:00 C1/刷新列表再压缩实装：C1从9张单列整行双行卡改为3×3紧凑卡（标题17/副13不变，paddingV7,H16,gapX8,gapY6,chevron18,radius16）；实测三行y424–626约203px，旧约686px，省约70%，9项+2旧操作+最近/热门标题入首屏；原9 IDs/循环/持久化保持，D-pad同行左右/同列上下已由fixtures真走9项。Trending标题右新增显式“加载更多”（主色实心，左）与“刷新”（tonal，右）等大icon pills实测约132×45px；移除trending-status的A/点此更多及点击焦点；loading隐藏/失败恢复，refresh-trending默认焦点保留；日程刷新也移入标题右refresh-calendar。host100%、fixtures77 PASS/0FAIL/纹理0。最终release944F7F3F…38,366,189B、fixtures78C7F31F…、replayD979111A…；MTP未连未部署；真机字体/触控待验，refresh-calendar仅视觉/编译非专项点击断言。详见 `docs/kazumi-search-refresh-implemented-20261221.md`。
>
> 2026-12-21 22:10 加载更多位置修订：用户明确按钮应在番剧卡片下面，已将它从标题行移至`trendingListBox_`之后的居中footer，标题行只留刷新；尺寸保持与刷新同token；Eden正式包真实网络按A验证offset20→total40且footer仍在最后一行下方；fixtures77 PASS/0FAIL/纹理0/host100%。新release `0F4B6A29…`38,366,189B，fixtures `DA91EB27…`，replay `BB9B9CA2…`；MTP检查时未连，新包未部署。上一版944F已真机通过但加载更多仍在标题行，需用新包替换。另提出字体/密度/去强调色计划未实施。详见 `docs/kazumi-loadmore-footer-fix-20261221.md`。
>
> 2026-12-21 22:50 播放器OSD增强：快进/后退显示中央瞬态OSD（目标时间、暖黄底部预览）；加载/缓冲OSD常驻并显示mpv真实`cache-speed`（实测80KB/s、缓存4%、已缓冲时间），底部时间行也有速度；进度条新小N头像透明PNG手柄（36/拖动40logical，44高hitbox），拖动本地预览、松手一次abs seek。真实本地mpv与80KB/s节流HTTP验证加载速度与±5/±10 OSD；host100%、fixtures77 PASS/0FAIL/纹理0。自动CUA拖动未命中游戏坐标，触屏/鼠标端到端拖动仍需人工确认；故障风险记录在案。最终release `72EF0BDD…`38,393,017B、fixtures `A15DEB4F…`36,156,601B、replay `33CE6C3A…`38,462,649B；MTP未连未部署。字体/强调色计划未实施。详见 `docs/kazumi-player-osd-20261221.md`。
>
> 2026-12-21 23:25 UI方向更新为“Kazumi内容细节 + Windows Metro直角磁贴 + 仅Switch默认取色/现有交互”。第一轮落地：全部自绘卡/chip/header/detail/player圆角归0；去描边改扁平色块；普通/选中导航为中性/accent实心直角磁贴（Borealis sidebar.cpp）；删除强调色设置/预设/文件并回归Borealis默认；保留主题三态与OLED。字号扩大：row19/15/gap3/chevron24、C1 padV9/gapY8仍3×3、header104×34 font16 icon17、BodyMedium16 LabelMedium15 BodySmall14/log14。实拍Light/Dark热门、搜索无结果九卡、Profile无强调色。最终fixtures77 PASS/0FAIL/纹理0、host100%，release `D87F6D27…`38,393,017B，fixtures `F3B05A2C…`，replay `6CA291E3…`；MTP未连未部署。后续功能移植及更多页面检查按`docs/kazumi-overnight-roadmap-20261221.md`持续到07:00。详见`docs/kazumi-metro-refactor-20261221.md`。
>
> 2026-12-22 01:53 功能增量：相关条目从多行死文本→独立直角磁贴`relation-<id>`，可控制器/触摸进入新DetailActivity；返回焦点回原磁贴。fixture新增进入subject960及返回恢复2条断言→79 PASS/0FAIL/mpv done/纹理0，host100%。release `DF1E5C2B…`38,393,017B，fixtures `436B1B18…`36,156,601B，replay `0B6580FC…`38,462,649B。MTP中途可见但deploy删旧后CopyHere挂起/设备消失，SD状态未知、部署未确认；重连须检查并回读SHA。详见`docs/kazumi-relation-tiles-20261222.md`。
>
> 2026-12-22 02:50 真机反馈二轮：Borealis延迟cursor描边按滚动祖先裁剪解决穿至上下dock；热门status下移并删A详情。Player恢复原深蓝面板OSD，提示单行16，debug常显；L/R禁用，ZL/ZR±10s、←/→±5s可长按≥420ms选中圆点拖拽并18→120时间秒/秒加速，松手一次abs seek；L3透明度/R3静音/+弹幕速度/−字号。搜索九卡换Kazumi分组：排序整行、7标签chips最多2选、季度整行、7星期chips最多2选、评分排名循环；自定义/收藏隐藏缺数据未伪造。host100%、最终fixtures **80 PASS/0FAIL/纹理0**。新release `EC94EF85…`38,393,017B、fixtures `182B3AA0…`36,222,137B、replay `425EC4FE…`38,466,745B。MTP回读设备仍是旧DF1E（CopyHere挂起），EC94未部署成功；详情见`docs/kazumi-switch-feedback-20261222.md`。
>
> 2026-12-22 02:59 规范化 **v0.9.0**（0.MINOR.PATCH按交付波次；docs/versioning.md），CMake project0.9.0无alpha后缀，NACP title KazumiNX/author phoenixkawasaki/version0.9.0，Sphaira与关于页可见。MTP脚本改UTF8BOM+不删不覆盖的版本化上传（KazumiNX-0.9.0.nro，冲突自动-rN），CopyHere flags0x614+STA DoEvents；实测PS5无需人工Enter成功，SD回读hash与local一致。Host100%、fixtures80 PASS/0FAIL/纹理0。最终release `CF15137C…`38,393,017B、fixtures`0C4DBE6C…`、replay`B2677129…`。已部署并回读校验；旧KazumiNX.nro保留，Sphaira选择0.9.0新条目。详见`docs/kazumi-versioning-mtp-20261222.md`。
>
> 2026-12-22 05:33 **v0.9.1**：搜索分组题材标签由7项扩到Kazumi完整15项，全部走Bangumi真实tag/tag2，两行8+7方形chips，两标签AND/替换次项/提升主项/持久化兼容不变。Host100%、fixtures80 PASS/0FAIL/mpv done/纹理0。最终release `C48D695F…`38,397,113B、fixtures `F364C3E4…`、replay `0BF197BE…`。MTP免Enter脚本再次成功上传`KazumiNX-0.9.1.nro`并回读同hash；SD有0.9.0/0.9.1，选0.9.1。详见`docs/kazumi-v091-search-tags-20261222.md`。
>
> 2026-12-22 05:40 **v0.9.2** PATCH：ZL/ZR首次自动repeat位于约250ms，旧阈值220误当第二次按下；改300ms让同一次长按进入圆点加速拖拽。Host100%、fixtures80 PASS/0FAIL/纹理0，release `B1B8F84C…`、fixtures`2512D8B2…`、replay`9A3F153B…`；免Enter第三次部署`KazumiNX-0.9.2.nro`回读同hash，选0.9.2；README/versioning更新。详见`docs/kazumi-v092-held-seek-20261222.md`。
>
> 2026-12-22 05:47 **v0.9.3** PATCH：评分/排名按Kazumi参考用“限定评分/限定排名”关闭/开启·阈值文案与动态状态；过滤/持久化/ID不变。Host100%、fixtures80 PASS/0FAIL/纹理0；release `3C796A35…`、fixtures`05386BE9…`、replay`B29FB15D…`；MTP免Enter第四次部署0.9.3回读同hash。详见`docs/kazumi-v093-filter-wording-20261222.md`。
>
> 2026-12-22 07:43 **v0.10.0**：用户实测通过后反馈两项修复。Emoji旧atlas源头SVG viewBox裁切（右侧3535槽/下侧3958槽触边）→用2048大viewBox、192px supersample、全glyph统一窗口重建3984完整图案，EmojiLab实拍全边界完整。搜索放送年份、限定评分、排名升级为双端范围：方形thumbnail滑条可触摸/DPad拖动+各侧“输入”软键盘手动填，450ms debounce；真实API rating上下界+air_date区间，0表示不限，数值范围1960–2026/0–10(0.1)/0–10000，旧单阈值/单年配置兼容。Host100%；fixtures真实Slider事件确认7.5–9.0/2020–2024/100–1000写入UI和请求，`build-logs/v0.4/20/20261222-074027-151`76 PASS/0FAIL/纹理0。release`FA57EF98…`42,572,921B，fixtures`20E68A78…`，replay`D596E38D…`；免Enter MTP部署0.10.0回读同hash。详见`docs/kazumi-v0100-ranges-emoji-20261222.md`。
>
> 2026-12-22 21:07 **v0.11.0**：用户实测v0.10通过。搜索评分/年份/排名改单轨**RangeSlider**：小号16×22方形双thumb、A切换端点、D-pad/触控拖动，两thumb之间accent填充代表筛选范围；年份下限1908（《Fantasmagorie》）；新增Animeko默认订阅的2个JSON-API播放源（AniWatch真实API验证；稀饭Next按schema/离线；余23个CSS源不在范围），Detail自动/手动/fallback统一接入；恢复完整CJK字体并CMake自动打包，修干净构建tofu。Host100%，最终GUI fixtures完整回放显示绿色ALL CHECKS PASS（`docs/ranges-emoji-20261222/v0.11-single-track-range-pass.webp`）；eden-cli包装异常未取得PASS计数。release`7AE3E5DB…`53,245,505B/fixtures`74A450D3…`/replay`7266A622…`，免Enter MTP部署0.11.0回读同hash。详见`docs/kazumi-v0110-dual-range-animeko-20261222.md`。
>
> 2026-12-22 22:00 **v0.12.0**：6.2"续航版1280×720(236.9PPI,9.33px/mm)手持审计。正文/说明/标签最小字号统一16px（labelSmall12/bodySmall14/labelMedium15/rowSubtitle15/optionChip15全升16，17–34标题不压小）；触控目标floor56px≈6.0mm用于刷新动作(原104×34→120×56)、tags/历史/删除×、详情操作/线路/集数/来源、搜索输入、设置/日志行；RangeSlider保留16×22小thumb/单轨accent区间但整条高56px、手势任意位置抓最近端点；OSD进度热区44→56。修Yoga minWidth导致输入文案消失。Host100%，最终GUI fixtures绿色REPLAY COMPLETE ALL CHECKS PASS，浅色/深色实拍无溢出。release`9F4EE158…`53,245,505B/fixtures`29B6DF2A…`/replay`1B35C8FD…`；MTP免Enter部署0.12.0并回读同hash。详见`docs/kazumi-v0120-handheld-readability-touch-20261222.md`。
>
> 2026-12-22 22:17 **v0.12.1** 用户反馈观感比v0.11差的后调整：保留全部16px文字；56px可见热区使chips像大键帽、范围卡空框输入过大、卡高显著，回调touchTargetMin→**48px≈5.15mm**、header112×48、各calls min48保持自然宽；RangeSlider热区56→**40**但全轨可拖/可见thumb16×22与accent范围不变；OSD热区恢复44防底栏顶高。浅/暗实拍恢复接近0.11节奏；Host100%，fixture GUI运行至自动正常退出（日志受Eden host写权限影响无计数）。release`D48328BF…`53,245,505B/fixtures`6CA8FB3B…`/replay`6C74826D…`；MTP免Enter部署0.12.1回读同hash。详见`docs/kazumi-v0121-layout-correction-20261222.md`。
>
> 2026-12-22 23:10 **v0.11.1** 用户明确回到0.11观感并从其入手：撤销全部0.12字号/触控试验。搜索精简重排为搜索框→结果反馈→搜索记录→清空搜索记录，只此三项控件；结果多页时加载更多复用推荐主色ExpandMore胶囊居中页脚。追番与历史页不再页尾清空全部，每张追番海报卡右上角与每条观看历史行内各嵌44×44垃圾桶（确认后单项删除；同ID收藏/历史互不影响；删后计数/焦点/空态正确）。旧点击历史词自删卡死修复（先聚焦稳定按钮、下一帧重建）。Host100%，最终GUI fixture绿色REPLAY COMPLETE ALL CHECKS PASS并实拍内嵌垃圾桶/删除后0/0。release`754ABD…`53,171,777B/fixtures`BEEE83C9…`/replay`5B73E317…`；已MTP免Enter部署0.11.1回读同hash。详见`docs/kazumi-v0111-simple-search-trash-20261222.md`。

对照：`reference/Kazumi/lib/pages/{popular,timeline,search,info,video,player,my,settings,plugin_editor}` 与 `docs/kazumi-uiux-refactor-v2.md`。结论：**视觉基底已开始对齐，功能页面和交互深度仍明显落后**。

## 已经对齐/部分对齐

- Switch 浅/深主题令牌色卡（`brls/background` / `text` / `header/subtitle` / `accent`）。
- 16px 卡片/ListTile、20px pill chip、1px outline、30px 页标题、5 列网格、右侧 `›` 箭头。
- 焦点光标圆角与卡片圆角一致；键位映射、焦点 ID/顺序、回放保持。
- 触摸基础：卡片/chip/入口 Tap、ScrollingFrame/Sidebar 原生触摸、播放器单击/横滑/双击 B。
- P0：评分格式、规则错误友好文案与重试、顶部 OSD 降噪/R3 调试层、退出确认与续播、弹幕避让/淡化。

## 未对齐（按优先级）

### P0：信息架构与核心流程

| 区域 | Kazumi 源项目 | 当前 KazumiNX | 缺口 |
|---|---|---|---|
| 时间表 | 顶部 7 天 TabBar（今天/周一…周日，带每天数量）、默认今天、左右滑切日、只看追番、逐日空/加载态 | 单列把所有天拼在一起，没有日期选择 | 整个时间表交互未做（v0.4 09） |
| 搜索 | 顶部 SearchBar、搜索历史、筛选 BottomSheet（类型/标签/日期/评分/排名/星期）、排序、图片搜索、结果摘要、分页加载更多 | 搜索入口 + 历史持久化/清空/单条删除（word chip + × 删除 chip）+ 热门词 + 排序/最低评分/年份/排名上下限/双星期/双标签 RowButton（保存至 store.json 下次恢复）+ 恢复默认筛选 + 每页16条加载更多 | 历史/排序/分页/评分/年份/排名区间/双星期/双标签组合已落地并回放，筛选偏好持久化、一键恢复默认、历史单条删除；仍无筛选 BottomSheet 的任意多选标签/多选星期/类型/NSFW、图片搜索、搜索建议 |
| 热门 | 顶部 SliverAppBar、热门/标签 ActionChip 切换、FAB 回顶、加载更多、线性进度条、代理浏览记忆 | 标题 + 刷新 + 分类 chip（6+更多）+ 状态栏可聚焦/触摸加载更多（trending-status）+ 5 列网格；L3 加载更多追加下一页、R3 回顶聚焦首卡 | 分类/加载更多/触摸状态栏加载/回顶已落地并回放；仍无可见 FAB/独立按钮、线性进度条、触底自动加载与浏览位置记忆 |
| 列表加载/空态 | 骨架/加载态、错误插画/重试按钮、空态提示、转场动画 | 仅 15px 状态文字（“加载失败: …”），旧响应/竞态仍有历史风险 | 07 列表加载重试未完成；无空态插画/错误卡片/骨架/动画 |
| 详情页 | 完整番剧信息：评分/排名/简介、标签、制作人员、角色、相关条目、评论、评分/吐槽入口；信息页 Tab | 头部卡（封面/标题/评分/排名/首播 + 标签 pill + 相关条目 multiline + 热门评论 compact，可加载更多最多4条）+ 简介 + 制作信息 infobox + 角色与声优卡 + 追番 + 规则源/线路/剧集 | 简介/标签/制作信息/角色/相关条目/评论（首屏2+加载更多）已落地并回放验证；评论只读无点赞/回复/评分吐槽/发评论；相关条目与角色卡不可点击、仍无信息页 Tab |
| 选集 | 网格/列表双视图、50/100 集分段条、当前集定位、线路选择底部面板、已看状态、批量下载 | 4列网格 / 单列列表（R3 切换）+ 50 集分页 chip + 线路 chip 横排 + 历史最近集高亮 | 分页/历史高亮/网格列表切换已落地并回放；仍无线路选择底部面板、批量下载、可见/触摸视图切换按钮，50集分段为 chip 非 50/100 滚动条 |
| 播放器控制 | 完整控制面板：进度拖动、倍速、清晰度/线路、字幕/音轨、音量/亮度手势、锁定、跳过时间设置、弹幕设置/源切换/发送、面板内选集和评论 | 键位：A 暂停、X 弹幕、Y OSD、R3 调试、B 二次确认、L/R ±10s、←/→ ±5s、L3 倍速、D-pad ↑/↓ 音量 ±5、RT 静音、LT 弹幕透明度 100/70/40%、Start 弹幕速度 1/1.3/0.7x、Back 弹幕字号 100/125/80%；我的→播放与弹幕设置可调音量/静音/透明度/速度/字号/显示区域（75/50/100%）/亮度（100/80/60%）/弹幕源（自动/弹弹play/中转）/跳过片头（关/90/60秒）/跳过片尾（关/30/60秒）；触摸单击 OSD/横滑 ±60s/进度条点击或拖动绝对 seek；以上播放器偏好保存 store.json 下次恢复 | 进度拖动/倍速/音量/静音/透明度/弹幕速度/字号/显示区域/亮度/弹幕源模式/跳过时间设置已落地并回放（自动跳过的边界逻辑有主机单测）；仍无清晰度、字幕/音轨、亮度触摸手势/真机背光、锁定、弹幕发送/搜索、播放中选集/评论 |
| 我的/设置 | 头像与账号区、外观（主题色/动态取色/OLED）、网络/代理、图片与规则镜像、弹幕设置、播放器设置、下载/缓存、规则管理/商店、日志、关于 | 我的页按「外观 / 网络与图片 / 播放与弹幕 / 应用」分组；主题、图片加速、强调色预设、OLED、播放与弹幕设置子页（音量/静音/弹幕透明度/速度/字号/显示区域/亮度/恢复默认）、运行日志页（last-run.log 最近 120/240/60 行，级别过滤、导出 last-log-export.txt、手动刷新）、关于、退出；追番/历史在另一个 tab | 设置分区、播放/弹幕设置子页、运行日志页（过滤+导出+刷新+行数上限）已落地；无账号、代理/网络设置、下载管理、规则商店/编辑器、日志搜索/自动刷新/自动滚动；主题/加速仍只有切换 |

### P1：组件系统/视觉语言

| 项 | 源项目 | 当前 |
|---|---|---|
| 图标 | Material Icons（Rounded/Outlined）贯穿导航、按钮、空态、FAB、播放器 | bundled Material Icons 字体已注册、IconLabel 已建立，RowButton/设置行/内容卡 `›` 已换 `chevron_right`，详情追番用 star/star_border 图标；其它导航/Sidebar/空态/FAB/播放器仍无统一图标 |
| 排版 | Material 3 `textTheme` 多级 token（headline/title/body/label），全页统一并支持系统字号缩放 | `core/ui_typography.hpp` 扩展 Display/Headline/Title/Body/Label token；主 UI 助手、设置页、日志页、详情页、main_activity 共 44 处数字字号替换为 token；仍留少数非标准 17/26 图标字号，未支持系统字号缩放 |
| 组件复用 | SearchBar、FilterChip、NavigationRail、FAB、BottomSheet、Dialog、Snackbar、卡片组件独立封装 | 页面内临时 helper（makeRowButton/makeChipButton 等），没有统一组件库 |
| 动效 | 页面转场、Tabs 弹性指示器、BottomSheet/SidePanel 滑入、FAB、骨架、淡入 | Borealis 默认淡入淡出；无滑入面板/弹性指示器/骨架/翻页动画 |
| 响应式 | 3/5/6 列随宽度断点，Rail/TabBar 随宽度切换，BottomSheet 自适应 | `posterGridColumns` 宽度断点 <1000→3 / 1000..2399→5 / >=2400→6，热门/搜索/追番及追加热门按列数排；当前 Eden 1920 宽运行 5 列。侧栏固定 224px、无 Rail/BottomSheet 自适应，未真机验证多宽度 |
| 主题能力 | 用户可选主题 seed 色、动态取色、OLED 纯黑、主题模式深/浅/跟随 | 深/浅/跟随系统 + OLED 纯黑开关 + 强调色四档预设（默认/洋红/绿色/橙色，`accent.txt` 持久化，重建生效）；无动态取色/任意 seed |
| 弹窗/提示 | 对话框、Toast/Snackbar、底部面板、退出确认对话框 | 基本用状态 Label；B 退出确认是底部提示文字，无通用对话框/Snackbar |
| 触摸 | 手势丰富（亮度/音量/双击快进/长按倍速），触摸目标与无障碍语义完整 | 基础 Tap/滚动/播放器单击横滑；无双击快进、长按倍速、亮度/音量手势；真机触摸未验收 |
| 其他页面 | 历史页、下载页、追评/评论、图片搜索、插件编辑器、插件商店、设置各分组子页、角色页、评价对话框 | 大多没有对应页面 |

## 建议下一批顺序

1. **先补信息架构 P0**：时间表逐日 Tab（09）、搜索历史/筛选/分页、列表空/错/重试（07）。
2. **详情页信息补全 + 选集面板**：简介/标签/角色/相关/评论；选集网格/列表 + 50/100 分段 + 已看/当前集。
3. **播放器控制面**：进度拖动、音量、倍速、清晰度、字幕/音轨、弹幕设置/源切换，再考虑评论/选集面板。
4. **设置与规则管理 UI**：参考 Kazumi 分区，逐项实现代理、播放器、弹幕、下载、账号、插件商店/编辑器。
5. **设计系统收口**：图标库、排版 token、通用组件、动效、响应式与 OLED/动态色。

> 原则：以上每一项都保持现有按键映射、焦点顺序、ID 与回放；新交互同时补触摸与手柄两条路径。
>
> 2026-12-23 00:05 **v0.11.2**：最终删除控件收敛——搜索历史逐条紧凑灰色×（与词chip天然同高；D-pad→/←）；追番无垃圾桶、卡片干净；仅观看历史右侧独立高114px中性垃圾桶窄栏（与卡同高，图标33px=1.5×），D-pad→选中确认只删该历史；作者统一Kazumi contributors / Animeko contributors / PhoenixKawasaki；关于行可选中弹窗显示源项目Kazumi + 参考Animeko/wiliwili完整URL及内置GPLv3原文（35,823B）。Host100%，最终GUI fixture绿色ALL CHECKS PASS并实拍搜索×/历史窄栏/About全文。release`47C04908…`53,207,709B/fixtures`223BC176…`/replay`3C42B2C1…`，MTP免Enter部署0.11.2回读同hash。详见`docs/kazumi-v0112-search-trash-about-20261222.md`。

### 2026-12-23 01:41 v0.13.0 最终整合：无dock、黑体粗二级标题、5列放大字卡、OSD、Bangumi授权同步、规则更新导入
- 最终实拍与协议细节见 `docs/kazumi-v0130-final-20261223.md`。主界面完全去顶栏；二级页标题自绘黑体加粗左对齐。卡片恢复174×280五列但标题18.4/评分16.8；搜索历史流式横排换行；历史垃圾桶等高；详情线路/分集按钮18px+10/18与追番一致；OSD紧凑/中性seek/加载帧+网速；作者仓库URL与多许可证二级页；Bangumi token授权+type2在看双向同步与本地toggle自动推送；规则在线/目录/URL导入。Host100%，最终fixture green PASS，MTP部署0.13.0回读hash一致。
