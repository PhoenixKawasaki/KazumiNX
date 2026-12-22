# KazumiNX v0.9.3：评分/排名限定开关文案对齐 + 部署（2026-12-22 05:47）

## 自主推进

对照Kazumi筛选页“限定评分 / 限定排名”的语义，把此前仍写“最低评分 / 排名上限”的控件对齐：

- `search-score`：关闭状态显示`限定评分：关闭`；启用显示`限定评分：开启 · 7.0+`或`8.0+`。实际行为仍是关闭→7.0+→8.0+循环，搜索请求/持久化不变。
- `search-rank`：关闭显示`限定排名：关闭`；启用显示`限定排名：开启 · 前1000名/前500名/前100名`。实际过滤与索引不变。
- 副标题同步为`关闭（不限）/7.0+/8.0+`与`关闭（不限）/前1000/前500/前100`，恢复默认筛选的标签文本同步。
- `search-rank-min`下限控件保持原行为作为组合约束。

PATCH版本 **0.9.2→0.9.3**；NACP验证`KazumiNX / phoenixkawasaki / 0.9.3`。

## 验证与产物

- Host：**100% passed**。
- Fixtures：`build-logs/v0.4/19/20261222-054404-383`，**80 PASS / 0 FAIL / mpv shutdown done / Texture errors: 0**。
- release：38,397,113 B，SHA-256 **`3C796A358F8806FEFAF70A04145DDB942E70B628E2404A2505558C0678105A75`**
- fixtures SHA：`05386BE9606FCD6815223D308CAC240BFF05D624CDE217C449019F20A004CCDB`
- replay SHA：`B29FB15D604B67BDDCFD10D0609F110485002B573EEC3F4A57B5AC02F53F91D6`
- MTP免Enter脚本第四次成功：`KazumiNX-0.9.3.nro` 38397113B `DEPLOY_EXIT=0`；SD回读SHA=`3C796A35…`与本地一致。回读副本`build-logs/p19-v093-20261222/device-readback/KazumiNX-0.9.3.nro`。
- Sphaira选**0.9.3**；旧无版本/0.9.0/0.9.1/0.9.2保留。

## 浅色主题实拍复核

- final v0.9.3 Eden light 实拍：`docs/kazumi-v093-20261222/search_filters_15_tags_light.webp`。Switch默认浅色底/蓝accent，15标签两行完整，无明暗主题专用硬编码；白底chip描边和文字对比正常。
