# 内置 Kazumi 规则快照

- 来源：上游 [Predidit/KazumiRules](https://github.com/Predidit/KazumiRules)（本次经官方镜像 `raw.gitcode.com/gh_mirrors/ka/KazumiRules` 拉取）。
- 快照日期：2026-12-20。目录共 14 条规则，`index.json` 是上游规则目录清单，不是规则文件。
- 规则格式：包含 XPath 与 API（`api` 9/10）两种；`LMM`、`mutefun` 的 `antiCrawlerConfig.enabled` 为 true，当前 Switch 端没有 WebView/验证码环境，会明确报错并跳过，不应当作可用源。
- 这些文件由 `CMakeLists.txt` 复制到 `romfs:/rules`，与 SD 卡 `sdmc:/switch/KazumiNX/rules/` 的本地规则一起被发现。当前**还没有**运行期订阅/自动更新；更新时需重新抓取快照并重新构建。
- 规则版权归各上游作者；若需再分发请核对上游仓库的许可与署名要求。
