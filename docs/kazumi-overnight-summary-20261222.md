# KazumiNX 2026-12-22 自主改进收尾摘要

最终交付 **KazumiNX 0.9.3**；作者 **phoenixkawasaki**；已完成构建、自动回归、三次最终小版本免交互MTP部署和最后一次SD回读校验。

## 本轮通宵完成的功能与视觉工作

1. **Metro直角磁贴视觉重构**
   - 全站圆角归零，统一4/8/12/16/24/32间距节奏；Switch默认浅/深令牌；删除自定义强调色偏好与accent文件。
   - Sidebar导航、趋势/分类/搜索/详情/日志操作行等统一强调色激活态、raised未激活态、Material图标与排版尺度。
2. **详情相关条目成为真实磁贴**
   - 每条相关动画独立`relation-<id>`可点击/触摸，进入新的DetailActivity；返回恢复原条目焦点；保留最多9条/+N摘要。
3. **时间表只看追番**
   - 新增`timeline_filter.hpp`纯逻辑和按ID收藏交集过滤；header按钮动态星标/强调色、空态提示、每日计数随追番过滤；host测试覆盖all/favorite/empty。
4. **真机cursor遮罩**
   - 修复延迟焦点描边越过滚动视口画到上下dock的根因：沿祖先ScrollingFrame逐层intersect Scissor。
5. **热门状态行**
   - 已加载下移；删除“· A 详情”；保留真实“加载更多”在内容末尾。
6. **播放器OSD恢复原样式并增强输入**
   - 原始深蓝半透明上下panel回归；提示一行16px并完整显示；调试信息默认常显。
   - L/R禁用；ZL/ZR±10s；←/→±5s；L3透明度、R3静音、+弹幕速度、−字号。
   - 长按ZL/ZR/←/→选中放大圆点，18→120时间秒/秒加速拖动，松手一次绝对提交；修正250ms首次repeat与220ms阈值冲突。
7. **搜索筛选按Kazumi分组重构**
   - 整行排序、15个题材标签chips两行8+7、最多两项AND与替换次项、放送季度整行、周几chips最多两项、限定评分/排名开关语义与阈值文案。
   - 自定义标签/日期/隐藏看过抛弃缺少数据模型，未放假控件。
8. **版本/元数据/部署**
   - 统一0.MINOR.PATCH规则与README/versioning；NACP title=`KazumiNX`, author=`phoenixkawasaki`, version=`0.9.3`，Sphaira可见。
   - MTP不再删除/覆盖同名文件，免Enter版本化上传；实测连续三次（0.9.1/0.9.2/0.9.3）无人工输入成功，每一次最终SHA-256回读确认。

## 最终验证矩阵

| 项目 | 结果 |
|---|---|
| Host单测 | 100% passed |
| Fixtures | 80 PASS / 0 FAIL |
| mpv shutdown | done / clean |
| Texture errors | 0 |
| 浅色实拍 | 0.9.3分组筛选正常、15标签完整 |
| 深色实拍 | 15标签完整、Kazumi参考分组布局 |
| OSD实拍 | 原layout、一行大提示、debug默认显示 |
| MTP部署 | 0.9.3上传DEPLOY_EXIT=0、无人工Enter、回读hash一致 |

## 最终包

- release `build-switch/KazumiNX.nro`: 38,397,113B / `3C796A358F8806FEFAF70A04145DDB942E70B628E2404A2505558C0678105A75`
- fixtures `05386BE9606FCD6815223D308CAC240BFF05D624CDE217C449019F20A004CCDB`
- replay `B29FB15D604B67BDDCFD10D0609F110485002B573EEC3F4A57B5AC02F53F91D6`
- 最终NACP：title KazumiNX, author phoenixkawasaki, version 0.9.3。
- SD卡已回读`KazumiNX-0.9.3.nro`，与local release同hash。SD还保留旧无版本及0.9.0–0.9.2文件以便回退；Sphaira启动请选择0.9.3。

机器可读清单：`docs/kazumi-v093-release-manifest.json`。

## 未能实体验证的范围

- 没有实体Switch控制器长按注入；held加速/释放以代码时序分析和fixture普通动作回归验证，仍建议真机手感确认。
- 自定义标签/自定义日期/收藏隐藏需扩展搜索API/本地观看状态模型，未冒充完成。
