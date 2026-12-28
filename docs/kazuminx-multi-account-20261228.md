# KazumiNX 应用内多本地档案（2026-12-28）

## 目标与范围

本次改动把原本混在 `sdmc:/switch/KazumiNX/store.json` 中的设备级设置和 Bangumi 用户数据拆开，并直接采用 Switch 启动时选定的系统本地账户（最多 8 个）自动进入其对应档案。每个 Switch 账户在本软件中自动对应唯一一个本地档案，档案可独立绑定一个 Bangumi 账号，账号凭证、收藏、观看历史/续播位置、偏好片源和搜索历史按档案保存；播放器偏好、搜索筛选偏好、封面缓存、界面语言和英文标题缓存仍是设备级设置。

后续“Switch 系统账户映射”改动同时更新了 KazumiNX 与 `reference/wiliwili`；未修改 `reference/Kazumi`。本轮没有推送到远端，也没有升级版本号；构建产物位于本地 `build-switch/`。

## 存储布局

基准目录仍是 `LocalStore` 默认路径的父目录，即 `sdmc:/switch/KazumiNX`。

```text
sdmc:/switch/KazumiNX/
  settings.json                 设备级设置
  profiles.json                 档案索引、提交标记、上次使用档案
  profiles/
    default/
      store.json                默认档案的账号与用户数据
    p<epoch>-<n>/
      store.json                新建档案的账号与用户数据
  store.json                    旧布局文件；迁移后保留，但不再读取
  store.json.bak                迁移前旧文件的备份（冲突时使用 .bak.N）
```

### `settings.json`

只包含设备级设置：

- `playerPrefs`：音量、静音、弹幕透明度/速度/字号/区域、亮度、弹幕源模式、跳过片尾秒数。
- `searchPrefs`：排序、标签、标签 2、评分上下限、年份/起止年份、排名上下限、星期筛选。新写入会包含 `maxScore`、`yearFrom`、`yearTo`，旧文件缺少这些字段时沿用原有兼容逻辑。
- `coverCacheMb`：封面缓存上限（MB）。
- `uiLanguage`：`zh-Hans` / `zh-Hant` / `en`。
- `englishTitles`：按 Bangumi 条目 ID 缓存的英文标题，全局共享。

### `profiles.json`

索引只保存档案显示名和不含账号信息的本地 ID，例如：

```json
{
  "version": 1,
  "lastUsed": "default",
  "profiles": [
    { "id": "default", "name": "档案 1" }
  ]
}
```

`lastUsed` 在用户选定档案并进入时写入（只新建档案不会更新它）；启动选择页用它显示“上次使用”高亮，并作为 B 键的默认入口。`profiles.json` 是新的多档案布局的提交标记。

### `profiles/<id>/store.json`

只包含当前档案的账号与用户数据：

- `bangumiToken`：当前档案的 Bangumi 个人访问令牌（PAT）。
- `bangumiUsername`、`bangumiUserId`：当前档案绑定的 Bangumi 身份。
- `favorites`：收藏条目列表。
- `favoriteStatus`：`条目 ID → 1..5` 的收藏分类。
- `favoriteUpdatedAt`、`favoriteRemovedAt`：收藏更新时间与本地删除标记。
- `history`：观看历史，含条目、集数、集标题和 `positionSec` 续播位置。
- `preferredRules`：`条目 ID → 手动选择的片源规则名`。
- `searchHistory`：当前档案的搜索历史。

令牌只可能出现在当前档案文件中，不会写入 `settings.json`、日志、选择页或本文档。选择页只读取令牌是否为空，以及 `bangumiUsername` 用于显示。

### 继续全局共享的文件

以下文件/目录没有搬进档案目录，仍由原有代码直接读写：

`theme.txt`、`oled.txt`、`image_accel.txt`、`proxy.txt`、`ech.txt`、`dandanplay.txt`、`danmaku_api.txt`、`rules/`、`cache/`（封面、字幕等）、日志和导出文件。

## 迁移规则

迁移由 `LocalStore::loadSettings()` 执行，完成后才选择档案、进入 `MainActivity`。

1. 只有在新布局尚未提交（不存在 `profiles.json`）且旧 `store.json` 存在时，才进入迁移。
2. 先用 `loadFromJsonString()` 解析旧文件，并拆成设置 JSON 和档案 JSON。
3. 旧文件先复制为 `store.json.bak`；若 `.bak` 已存在则使用 `.bak.1`、`.bak.2` 等，旧的备份不会被覆盖。旧文件本身不删除、不截断。
4. 依次写入：
   - `profiles/default/store.json`（账号、收藏、历史、偏好片源、搜索历史）；
   - `settings.json`（播放器/搜索偏好、缓存、语言、英文标题缓存）；
   - `profiles.json`（最后写入，作为提交标记）。
5. 任何一步在 `profiles.json` 写入前失败，下一次启动仍会看到“无索引 + 旧文件存在”，并用旧文件重做拆分，避免把写了一半的新布局误认为已提交而丢掉旧设置或账号数据。
6. `profiles.json` 一旦存在，旧 `store.json` 永久被忽略；即使旧文件之后被修改或替换，也不会覆盖新布局。

旧文件损坏或无法读取时，仍会保留原文件/备份，并为默认档案建立空数据，同时记录启动提示。旧文件不需要手删；删除或移动备份不会影响新布局。

注意：索引是提交标记。如果手动删除 `profiles.json`，同时又保留着旧 `store.json`，下次启动会按旧文件重新迁移；如果希望继续使用新布局，应保留索引，而不是依赖旧文件。

## 损坏、缺失与恢复

- `settings.json` 无法解析或已知字段类型错误：备份为 `settings.json.bak`，恢复默认设置，并在启动后提示。当前档案数据不受影响。
- 当前档案 `store.json` 缺失：进入未登录空档案，并提示“档案数据缺失，已使用空档案”。
- 当前档案文件读取失败：保留原文件，使用空档案并提示；不会改写其他档案。
- 当前档案 JSON 损坏或已知字段类型错误：备份当前文件为 `.bak`，进入空档案并提示；选择页会标记“档案数据异常，进入后将使用空档案”。
- `profiles.json` 损坏：先备份，再扫描 `profiles/` 下 ID 合法且具有 `store.json` 的目录重建索引。没有可选目录时创建默认档案。重建时不能找回被损坏索引中的自定义显示名，名称会按扫描顺序回退为默认名。
- `profiles/*/store.json` 损坏后，其 `.bak` 会保留，普通加载只会重置该档案的内存数据；其他档案文件不参与覆盖。
- 对新建档案默认使用空的 `store.json`，不会复制其他档案的令牌、收藏或历史。

## 启动流程

启动顺序在 `src/main.cpp` 中明确分开：

1. 打开日志、初始化 curl。
2. 调用 `LocalStore::loadSettings()`：读取/迁移设备设置和档案索引，**不读取账号档案内容**。
3. 按设备设置初始化界面语言、封面缓存/MPV 缓存预算。
4. `Application::init()`、`createWindow()`、字体、emoji、主题、图片加速。
5. 读取 Switch 系统本地账户（`accountListAllUsers`，最多 8 个），并按昵称唯一匹配把旧版本地档案迁移到对应账户；直接取 `accountGetPreselectedUser`（回退 `accountGetLastOpenedUser`）选定的系统账户，没有 Switch 账户服务（桌面/部分模拟器）时直接进入默认或上次档案。应用内没有账户或档案选择页。
6. 显示启动/恢复提示；用户确认后才继续交互。
7. 对系统选定的 Switch 账户只调用一次 `activateSystemProfile(accountId, nickname)`：首次进入自动创建空档案，随后加载该档案并写入 `lastUsed`，再直接 push `MainActivity`。

应用运行后没有切换档案的入口，也不重新调用 `loadSettings()` 或重新加载 `LocalStore`。`MainActivity` 及其同步线程只看到选定档案的内存快照，因此不会在同步进行中切换到另一个账号。

`MainActivity` 以 `AppletFrame` 承载 TabFrame；运行中没有档案切换入口，切换 Switch 账户需退出并重新从对应账户启动。`MainActivity` 保留退出确认的 B 键处理。

## 启动行为（无应用内选择界面）

- 两个软件（KazumiNX 与 wiliwili）的内部选档界面已删除：`ProfileSelectActivity`、`ProfileActivity` 及启动调用均已移除。
- 启动时直接用 Switch 系统选中/最近打开的系统账户定位 `nx-<UID>` 档案；首次进入自动创建空档案，然后直接进入 `MainActivity`。没有 A/B/X/Y 选择账户、没有档案行列表、没有“谁来游玩”页面。
- `我的` 页的“本地档案/新建本地档案”区已移除；账户数量与账户本身由 Switch 系统设置管理。

档案 ID 由 Switch 账户 UID 生成：`nx-<16位十六进制uid[0]><16位十六进制uid[1]>`。KazumiNX 与 wiliwili 使用完全相同的 ID 生成规则，因此同一个 Switch 账户在两个软件中对应同一个账户键，而各自的数据目录、登录信息和设置互不混用。

## 登录、退出与同步边界

- PAT 授权调用既有 `saveBangumiAuth()`，只写入当前档案的用户文件；登录完成后同步线程读取的也是当前档案令牌。
- 退出授权调用 `clearBangumiAuth()`，只清当前档案的 token/username/userId；收藏、历史、偏好片源和搜索历史保留，与旧行为一致，其他档案不受影响。
- 同步只抓取当前档案的 token 与当前档案数据，合并写回当前档案；同步线程启动后没有档案切换路径。
- 在 A 档案登录、退出、重新登录都不会改变 B 档案的凭证或用户数据；A、B 的登录身份由各自档案文件独立维护。

## 安全与健壮性

- 档案 ID 只允许 1–64 个 ASCII 字母、数字、`-`、`_`；拒绝 `..`、`/`、`\`、空格等，避免路径穿越。新建 ID 为 `p<epoch>-<n>`，默认 ID 为 `default`。
- 显示名会移除 ASCII 控制字符、合并并裁剪空白，并按 UTF-8 码点限制为最多 64 个字符；任意 Unicode 名称通过 JSON 转义保存，不参与路径拼接。
- 选择页只把显示名/用户名作为文本输出，不显示或记录 token 内容；日志只记录档案 ID（例如 `Profile selected id=...`），不打印令牌。
- 档案索引与档案文件使用临时文件写入后替换；迁移先写新文件并最后提交索引。
- 新布局的已知字段会做 JSON 类型校验；类型错误被视为损坏并保留备份，而不是静默当作空值。

## 已知限制

- 不支持运行时切换档案；切换必须退出并重启。应用会保留选择页在 Activity 栈中的实现细节，因此选择页不是运行中可返回的“切换页面”。
- 每个档案需要单独完成一次 Bangumi PAT 授权；没有跨档案复制授权或合并收藏的功能。
- 删除档案会删除本地数据且不可从应用内恢复；只有保留在 `profiles/<id>/store.json.bak` 之内的损坏文件备份可人工恢复。
- 同步仍是单账号流程，运行期间不会为其他档案启动第二套同步。
- `profiles.json` 损坏后重建列表时，自定义显示名无法从目录恢复，会回退为默认名称；账号/用户数据仍在各自 `store.json` 中。
- 语言、主题、播放器/搜索偏好、封面缓存、英文标题缓存和规则/代理/缓存/日志是本设备全局项，不会随档案不同而不同。

## 登录串号问题的定位与追加修复（2026-12-28 晚）

用户反馈“分别选择两个本地账户，登录的却是同一个”。先通过 MTP 以只读方式检查了 Switch SD：

- `profiles.json` 当时只有一个 `default` 档案，`profiles/` 下也只有 `default/store.json`；没有第二个档案目录或索引项。
- 旧 `store.json` 和 `profiles/default/store.json` 都保存同一条令牌（SHA-256 前缀一致）和同一个 Bangumi 用户 ID；没有发现第二份独立档案数据。
- 当时版本只有 1 个档案时会自动进入 `MainActivity`，而选择/管理页只在启动时检测到至少 2 个档案才出现。因此，应用内原本没有从单档案创建第二个档案的入口。若用户或测试工具通过复制 `profiles/default/store.json` 手工创建第二档案，会连同 `bangumiToken` 一起复制，两个档案自然会登录同一账号。这是当时确认的可用性/数据入口缺口。

追加修复：

- `我的` 页最下方增加“本地档案”区，显示当前档案和档案数量，并提供“新建本地档案”按钮。按钮仅调用空档案创建 API，不切换当前档案、不重载、不同步。
- 选择页/管理页的默认名生成改为共享 `LocalStore::suggestProfileName()`，保证新建档案名称按当前语言生成并避开已有名称。
- `ProfileSummary` 增加 `bangumiUserId`。Bangumi 授权成功后，如果同一个 Bangumi 用户 ID 已绑定在另一档案，先显示提示，列出该档案并让用户选择“取消”或“仍然绑定”。这样即使粘贴了同一账号的 PAT，也不会在无提示的情况下再保存一份。
- `MainActivity` 启动和授权成功日志增加当前档案 ID（以及启动时的档案名/登录布尔值），但不输出令牌；新建档案日志记录新 ID、名称和仍然生效的当前 ID。
- fixtures 回放增加断言，确认“我的”页存在 `local-profile-current`、`local-profile-new`，同时保持原有手柄导航顺序不变（新区块放在页面下半部）。

正确创建第二个账号的步骤：

1. 启动新版本 `KazumiNX-0.16.3.nro`，进入 `我的`。
2. 滚到页面底部的“本地档案”区，按 A 或轻触“新建本地档案”，按“确定”关闭提示。
3. 退出并重启。启动选择页现在会出现“档案 2”，进入它。
4. 进入后确认 `我的 > Bangumi 账号` 显示“未授权”，再输入第二个账号的 PAT。若仍自动显示上一个账号，应先停止登录并把 `last-run.log` 和 `profiles.json` 提供给排查。
5. 如果已经通过复制文件产生两个相同令牌的档案，可进入该重复档案，在 `我的` 页选择“退出 Bangumi 授权”，它只清除当前档案的 token/username/userId，不会影响原档案；随后再登录第二个账号。或者删除该重复档案后通过“新建本地档案”重新创建。

**当前验证状态：** 由于检查时 SD 上只有一个档案，无法从现场数据重现“两个档案同时存在”的失败状态；上述修复已通过主机测试、编译和静态检查，并在 Switch SD 上部署了版本化 NRO。真实双账号登录、选择页交互和重启后的身份仍需用户在 Switch 上用新包复测；在用户确认前，不把该场景标记为已通过。

## 每次启动先选“谁来游玩”（2026-12-28 再次追加）

按用户要求，启动流程调整为与 wiliwili 一致：无论本地档案数量是多少，启动后首先出现“谁来游玩”界面。本地档案在这里区分；每个本地档案的 Bangumi 登录信息只属于该档案。

- `src/main.cpp`：删除单档案直接进入 `MainActivity` 的分支；启动统一 push `ProfileSelectActivity`。
- `src/pages/profile_select_activity.cpp`：页面标题改为“谁来游玩”；档案行主标题始终使用本地档案名（空名显示“未命名档案”），不再用 Bangumi 用户名充当主标题；副标题只显示登录状态（“未登录 Bangumi”/“已登录 Bangumi：用户名”）。
- `build-logs/extra-translations-en.py`、`src/core/i18n_table.hpp`：新增“谁来游玩”及本地名/登录状态分离的三语文案并重新生成词表。
- `tests/ui_replay.cpp`：fixtures 回放启动时先按 A 进入高亮档案，再执行原有主界面回放。
- `tests/test_core.cpp`：增加新文案的三语断言。

## 修改文件

核心数据层：

- `src/core/store.hpp`、`src/core/store.cpp`
  - 拆分 `settings.json`、`profiles.json`、`profiles/<id>/store.json`。
  - 新增档案索引 API、启动设置加载 API、档案加载/激活 API、创建/重命名/删除 API、摘要/提示 API。
  - 新增 `suggestProfileName()` 和摘要中的 Bangumi 用户 ID，用于应用内默认名生成和重复账号提示。
  - 实现无损旧 `store.json` 迁移、备份、索引提交标记、损坏恢复和类型校验。
  - 保留旧公开方法和 `toJsonString()` / `loadFromJsonString()` 往返兼容性。

启动与界面：

- `src/main.cpp`：启动先加载全局设置，窗口/主题完成后统一进入“谁来游玩”选择页；选中后加载档案并进入 `MainActivity`。
- `src/pages/profile_select_activity.hpp/.cpp`、`src/view/startup_notices.hpp`：启动“谁来游玩”选择/管理页、本地名与登录状态分离显示、三语提示与启动恢复提示；默认名改用共享的 `suggestProfileName()`。
- `src/pages/main_activity.cpp`：`MainActivity` 的 B 键改为退出确认，防止返回选择页；新增“我的 > 本地档案”新建入口、重复 Bangumi 账号提示和档案 ID 诊断日志。
- `CMakeLists.txt`：纳入新页面源文件。
- `build-logs/extra-translations-en.py`、`src/core/i18n_table.hpp`：新增选择/管理/提示文案的简体、繁体、英文条目。

测试与评测脚本：

- `tests/test_core.cpp`：新增 `testMultiProfileStore()`，覆盖迁移、迁移打断恢复、两档案隔离、退出/重新登录、全局设置共享、重命名/删除与最后档案保护、路径安全、字段类型错误、档案/设置/索引损坏恢复，以及新增三语文案。
- `tests/ui_replay.cpp`：增加“我的”页新增档案入口 ID 的存在性断言，不改变既有手柄焦点顺序。
- `scripts/test_eden.ps1`：fixtures 清理改为删除 `settings.json`、`profiles.json`、`profiles/` 和旧 `store.json`；结束断言改为读取新布局的 `settings.json` 与当前 `lastUsed` 对应档案的 `searchHistory`。

## 本地审阅补丁

本地 git 基线是最小重置环境（`src/`、`tests/` 等整体未跟踪），因此不能直接用本地 `git diff` 呈现本轮改动。核对用的统一补丁已生成到：

`build-logs/kazuminx-multi-account-20261228.diff`

补丁以本轮开始前已发布的 v0.16.3 源码提交 `fc027a8d8385d6458ed51bb08b84e168e9caa89c963c0f673928d91ae18c8a34` 为基线；该基线来自 GitHub 源码包，未把本轮改动提交到本地仓库或远端。补丁包含 15 个文件的源码/测试/脚本/文档变更；其中 `build-logs/extra-translations-en.py` 在本轮开始前就是本地工具文件、不在已发布源码中，所以补丁中呈现为新文件，本轮对它只追加了档案相关翻译条目；对应的生成结果也见 `src/core/i18n_table.hpp` 的差异。

## 验证记录

### 主机单测

命令：

```bash
wsl.exe --exec bash -lc 'cd /mnt/d/Project/Homebrew && bash scripts/build_host.sh'
```

结果：`1/1 Test #1: kazumi_core_tests ... Passed`，`100% tests passed, 0 tests failed out of 1`。新增 `testMultiProfileStore()` 包含 322 个 `EXPECT` 断言，并继续运行原有 `testLocalStore()` 等全部主机测试。

### Switch 构建

命令：

```bash
wsl.exe --exec bash -lc 'cd /mnt/d/Project/Homebrew && bash scripts/build_switch.sh'
wsl.exe --exec bash -lc 'cd /mnt/d/Project/Homebrew && bash scripts/build_switch.sh --fixtures'
```

结果：

- 正式包 `build-switch/KazumiNX.nro`：构建成功，大小 **53,860,181 字节**，SHA-256 `b8dd0917ce9aec902569ffc80ec99989459139a955dfdf98767e5beeb25a2123`。
- fixtures 包 `build-switch/KazumiNX-fixtures.nro`：构建成功，大小 **51,623,765 字节**，SHA-256 `2219326488c22765f7a1e9acf7aa74bf82f3bb3bb07f50b0faeef41ff97dbd2d`。
- 正式包仍内嵌 `0.16.3`；`build-logs/check_artifact_current.py` 输出 `STALE_COUNT 0`，表示正式 NRO 的修改时间不早于全部 `src/`、`tests/`、`scripts/` 及构建清单源文件。
- fixtures 构建后再构建正式包，`build-switch/KazumiNX.nro` 未被 fixtures 包覆盖；两个产物均保留在本地。

追加修复后的当前构建（取代上面初次多档案构建的产物）：

- 正式包 `build-switch/KazumiNX.nro`：**53,868,373 字节**，SHA-256 `01c3cfed71df8359904c106e315bd1553483dfe5da7fbc6284a98b368e4f4f79`；仍内嵌 `0.16.3`，`STALE_COUNT 0`。
- fixtures 包 `build-switch/KazumiNX-fixtures.nro`：**51,627,861 字节**，SHA-256 `7736e60231c501409618021367666be37df99d965ad243cdc97caaafb8d15cb0`。
- 追加修复的主机测试仍为 `1/1 passed`，新增测试断言增至 322 条；三语显式 key 检查为 `missing 0`。

“每次启动先选谁来游玩”改动后的当前构建（2026-12-28 21:35–21:37）：

- 正式包 `build-switch/KazumiNX.nro`：**53,868,373 字节**，SHA-256 `112890c8ed3d50d3783ecd18566497099aa62a563068135fa5dbb15594a0143d`；`build-logs/check_artifact_current.py` 输出 `STALE_COUNT 0`。
- fixtures 包 `build-switch/KazumiNX-fixtures.nro`：**51,627,861 字节**，SHA-256 `ca696971a4eea1564552caf67056a7d0e28ff1ec88695746e8f8b0a96baeb530`。
- 主机单测重新运行：`1/1 Test #1: kazumi_core_tests ... Passed`，`100% tests passed, 0 tests failed out of 1`。
- fixtures 回放已加入启动时按 A 进入高亮档案的步骤；Eden 图形化回放与真机双账号复测仍未完成。

### 模拟器 / 真机

- `scripts/test_eden.ps1` 已按新存储布局更新，并通过 PowerShell 语法解析检查。
- 第一次尝试时检测到已有 Eden 会话（PID 32500）而拒绝启动；该会话随后关闭。
- 第二次（关闭会话后）尝试 `build-logs/v0.4/00/20261228-211949-162`：Eden 进程启动后能够进入应用初始化，但写 `C:\Users\MSI\AppData\Roaming\eden\sdmc\switch\KazumiNX\last-run.log` 持续返回 `Permission denied`，约 13 秒后退出，未生成新增的 `last-run.log`，脚本报告 `No fresh application log in run 1`。因此没有可采信的 fixtures PASS 结果；测试前备份的 Eden AppData 已完整恢复（263 文件、346,158,430 字节）。
- Switch MTP 已连接。已把本次“谁来游玩”改动的正式 NRO 部署为 **`KazumiNX-0.16.3.nro`**（53,868,373 字节，SHA-256 `112890c8ed3d50d3783ecd18566497099aa62a563068135fa5dbb15594a0143d`），没有覆盖 SD 上旧的 `KazumiNX.nro`。启动选择页、创建第二档案、真实双账号登录和重启验证仍需用户在 Switch 上完成。
- 改为“每次启动先选档案”后再次尝试 fixtures 回放（`build-logs/v0.4/00/20261228-213745-948`、`20261228-214009-877`）：Eden 仍因宿主文件写入 `Permission denied`（含 `last-run.log` 与 nand 内容）无法产生新应用日志，未获得运行时 PASS；测试前状态已从 `build-logs/eden-userdata-backup-20261228-071253` 恢复。
- 因而以下内容仍属于未验证项：Switch 上“我的 > 新建本地档案”的实际操作、模拟器/真机上的选择页渲染与 A/B/X/Y 操作、触摸模式与手柄 B 键路径、真实 Bangumi 两账号登录/退出/同步、重启后的 `lastUsed` 高亮、以及 SD 卡实际文件系统上的迁移和损坏恢复。

可在关闭已有 Eden 会话后重新运行（fixtures 包已经构建）：

```powershell
pwsh -NoProfile -File scripts\test_eden.ps1 -Package build-switch/KazumiNX-fixtures.nro
```

## Switch 实机档案状态（2026-12-28 21:37–21:40）

- 实机 `last-run.log` 的 21:29 记录显示启动页确实加载了 2 个本地档案（`ProfileSelectActivity pushed profiles=2`），焦点在 `profile-row-default` 与 `profile-row-p1798464521-0` 之间移动，随后选中 `default` 并记录 `active profile id=default`。这证明选择页在两档案情况下能在 Switch 上正常工作。
- 通过 MTP 只读检查两个档案文件：
  - `default`：令牌、Bangumi 用户 ID、收藏、历史、偏好片源和搜索历史与检查前一致；只把 `profiles.json` 中的显示名从“档案 1”改为 `kanata`，没有改动 `profiles/default/store.json`。
  - `p1798464521-0`：显示名“档案 2”，`store.json` 中令牌为空、用户 ID 为 0、收藏/历史/搜索历史为空。
- 当前 SD 上的 `KazumiNX-0.16.3.nro` 是“每次启动先选谁来游玩 / 本地档案名优先”的构建，回读 SHA-256 为 `112890c8ed3d50d3783ecd18566497099aa62a563068135fa5dbb15594a0143d`；SD 上旧的 `KazumiNX.nro` 仍是 `01c3cfed…f4f79` 构建。请启动版本化文件。
- 仍需用户在 Switch 上确认：新包启动时是否始终显示“谁来游玩”页面、`kanata` 与“档案 2”是否分别显示本地档案名和各自的 Bangumi 状态、选择“档案 2”后是否先显示未登录再单独登录第二个账号，以及重启后上一次玩家高亮是否正确。真实双账号的在线登录/同步尚未在实机上完成验收。

## Switch 系统账户自动映射（2026-12-28 晚最终调整）

用户明确：Switch 一共可创建 8 个本地账户；每个 Switch 本地账户对应两个软件（KazumiNX、wiliwili）各自的一个本地 profile；选择游玩账户时就自动选中对应 profile，不再额外选择或创建档案。

实现：

- 新增 `src/core/switch_accounts.hpp/.cpp`：通过 libnx `accountListAllUsers` 读取 Switch 系统本地账户（`ACC_USER_LIST_SIZE = 8`），读取昵称；通过 `accountGetPreselectedUser`→`accountGetLastOpenedUser` 取得首选账户。桌面构建或账户服务不可用时返回空列表。
- 档案 ID 固定为 `nx-<16位uid[0]><16位uid[1]>`（小写十六进制）。KazumiNX 与 wiliwili 使用相同规则，同一个 Switch 账户在两个软件中使用同一账户键，但数据分别保存在各自目录。
- `LocalStore::activateSystemProfile(accountId, nickname)`：首次进入自动创建空 `profiles/<nx-id>/store.json` 并同步昵称为显示名；之后加载该档案并记录 `lastUsed`。
- 按要求进一步删除应用内两个选档界面：KazumiNX 的 `ProfileSelectActivity` 文件、CMake 源文件和启动调用已删除；启动时直接用 Switch 预选账户（回退最近打开账户）自动进入其 `nx-<UID>` 档案，不再出现任何内部账户/档案列表。`我的 > 本地档案/新建本地档案` 也保持移除。
- 启动时没有 Switch 账户服务则回退到上次使用/默认档案直接进入 `MainActivity`（桌面和部分模拟器路径）。
- 迁移旧版本地档案：`LocalStore::migrateLegacyProfilesToSystemAccounts()` 先按昵称（忽略 ASCII 大小写）唯一匹配并移动旧档案到对应 `nx-` 账户；若只有一个旧档案则迁移到首选/唯一 Switch 账户；不唯一或无法匹配的旧档案保持原样，不复制登录信息。实测 SD 上 `kanata` 显示名可与同名 Switch 账户自动匹配并迁移；`档案 2` 因不唯一匹配保持未映射。
- 主机测试新增 `testSystemAccountProfiles()`：覆盖账户首次自动建档、两个账户令牌/用户 ID/数据隔离、昵称同步、单旧档案移动迁移、多旧档案按昵称唯一匹配迁移。主机测试结果：`1/1 Test #1: kazumi_core_tests ... Passed`。

最终本地构建（2026-12-28 22:05–22:06，版本 **0.17.0**；已删除应用内选档界面）：

- `build-switch/KazumiNX.nro`：**53,860,181 字节**，SHA-256 `3fdbd1ee400d4395196d2cd46ac56a1dcc514c38f151d87acab3fe5dd52dd627`（同一 0.17.0，已把启动时“先读预选账户再枚举账户”的顺序改动编入）；NACP 版本 `0.17.0`；`check_artifact_current.py` 输出 `STALE_COUNT 0`。
- `build-switch/KazumiNX-fixtures.nro`：**51,623,765 字节**，SHA-256 `d71662469bcb55780dcee8d0cdbe2e52ee22e04ea7d2544afe1af3aaa7db8330`。
- 主机测试：`1/1 Test #1: kazumi_core_tests ... Passed`。
- 本次部署尝试时 Switch 未连接 MTP（设备列表只有本机磁盘），因此新包尚未写入 SD；SD 上仍是旧构建。新包需用户手动复制或连接 MTP 后部署。
- 仍未在实机验证：Switch 账户服务在 hbmenu/applet 模式下的账户读取、真实账户与旧 `kanata` 档案迁移、两个软件同一账户的登录隔离。Eden 回放仍因宿主文件 `Permission denied` 无法产生新应用日志。
