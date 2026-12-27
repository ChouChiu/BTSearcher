# BTSearcher

跨平台 BitTorrent、磁力链接与公开资源聚合搜索桌面客户端，基于 C++23、Qt 6 Widgets 与 Fluent 风格组件库 [ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools) 构建。

[English](README.en.md)

## 主要能力

- 并发检索 54 个免登录、无 Cloudflare 拦截的公开数据源（45 个默认启用，9 个可在设置中按需开启），并支持自定义 Torznab（Jackett / Prowlarr）端点。
- 直接在搜索框输入作品 ID 或网页链接（IMDb、TMDb、豆瓣、TVMaze、Bangumi、AniList、VNDB、ISBN-10/13、Steam、Deezer、Apple Music / iTunes 或 `music:` 查询），自动解析标题与别名并缓存 7 天。
- 从发布标题识别分辨率、压制来源、HDR、音轨、版本号、发布组与季集信息，支持主次组合排序、关键词二次筛选、跨站 InfoHash 去重与发布组分组视图。
- 本地 SQLite 存储收藏夹与搜索历史，API Key 与代理密码通过 Qt6Keychain 保存在系统密钥链中。
- 支持全局与单站代理配置、站点连通性测试、跟随系统/浅色/深色主题（含高对比度适配）、中英文实时切换与完整键盘操作。

## 内置数据源

所有内置站点均免登录访问，可在设置中调整镜像地址或单独开关：

- 影视：YTS、EZTV、showRSS、YYeTs（人人影视归档）、PeerTube（Sepia Search）、Torrentio（IMDb）
- 动漫：Nyaa、Mikan（蜜柑计划）、DMHY（动漫花园）、Bangumi.moe（萌番组）、AnimeTosho、NekoBT、SeaDex、SubsPlease、TokyoTosho；可在设置中按需开启 AniBT、ANi（ani.rip）、Tsukihime、AcgnX（末日动漫）、AcgnX Global、AnimeGarden、ACG.RIP、KissSub（爱恋动漫）
- 游戏与主机 ROM：FitGirl Repacks、FreeGOGPCGames、SteamRIP、ByrutGame、ByXatab、Vimm's Lair（主机 ROM）、hShop（3DS）
- 书籍、漫画与论文：Internet Archive、Project Gutenberg、LibriVox、AudiobookBay、LibGen、Standard Ebooks、arXiv、GetComics
- 音乐与音频：NNM-Club、ccMixter（Internet Archive 同步覆盖 `audio` 与 `etree` 现场录音）
- 开源系统与学术种子：LinuxTracker、Academic Torrents、DistroWatch（发行版种子）
- 综合索引：The Pirate Bay、RuTor、MegaPeer、TheRARBG、TorrentDownloads、Knaben、Torrents-CSV、BitSearch（SolidTorrents）、BT4G、LimeTorrents
- NSFW：Sukebei Nyaa（默认关闭，可在设置中开启）

## 元数据 ID 检索示例

以下来源均无需 API Key 即可解析，配置可选的 TMDb / OMDb API Key 可获取更完整的影视海报与评分：

- IMDb：`tt0137523`、`imdb:tt0137523` 或 IMDb 作品页链接
- TMDb：`tmdb:550`、`tmdb:movie:550`、`tmdb:tv:1399` 或 `themoviedb.org` 链接（未配置密钥时通过 Wikidata 自动解析）
- 豆瓣：`douban:1292052`、`douban:movie:1292052`、`douban:book:1007305` 或 `douban.com/subject/...` 链接
- TVMaze：`tvmaze:82` 或 `tvmaze.com/shows/82` 链接
- Bangumi：`bgm:400602`、`bangumi:400602` 或 `bgm.tv` / `bangumi.tv` / `chii.in` 链接
- AniList：`anilist:154587`、`anilist:manga:105398` 或 `anilist.co` 链接
- VNDB：`vndb:v17` 或 `vndb.org/v17` 链接
- ISBN：有效 ISBN-10 / ISBN-13 或 `isbn:...`
- Steam：`steam:1245620`、`steamappid:1245620` 或 Steam 商店链接
- 音乐（Deezer / Apple Music / iTunes）：`deezer:album:<id>`、`deezer:track:<id>`、`deezer.com` 链接、`itunes:<id>`、`music.apple.com` 链接或 `music:<关键词>`

## 常用快捷键

- `Ctrl+F` / `Ctrl+L`：聚焦搜索框
- `Ctrl+Shift+F`：聚焦二次筛选框
- `F5`：重新搜索；`Esc`：取消当前搜索或关闭浮层
- `Ctrl+1` / `Ctrl+2` / `Ctrl+3`：切换搜索、收藏夹、历史记录
- `Ctrl+G`：切换列表视图与发布组分组视图
- `Ctrl+Shift+D`：显示或隐藏右侧详情面板
- `Ctrl+C`：复制选中项磁力链接（支持多选批量复制）
- `Ctrl+O` / `Enter`：在外部 BT 客户端打开选中项或执行主操作
- `Ctrl+D`：收藏或取消收藏选中项
- `Delete`：删除收藏夹或历史记录中的选中条目
- `Shift+F10`：打开当前焦点行的右键菜单
- `Tab` / `Shift+Tab`：在界面控件间移动焦点
- `Ctrl+,`：打开设置；`F1`：快捷键列表；`Shift+F1`：关于；`Ctrl+Q`：退出

## 构建与运行

需要支持 C++23 的编译器（GCC 13+ / Clang 16+ / MSVC 19.36+）、[xmake](https://xmake.io) >= 2.9，以及 Qt 6.9+（`Core`、`Gui`、`Widgets`、`CorePrivate`、`GuiPrivate`、`WidgetsPrivate`、`Network`、`Sql`、`LinguistTools`、`Test`；在 Linux 上从源码构建 `Qt6Keychain` 时还需 `QtDBus` 与 `libsecret-1`）。

Linux 默认启用 `--system_deps=y`，通过 `pkg-config` 优先使用系统 `pugixml`、`spdlog`、`nlohmann_json`、`re2` 与 `gtest`；`Qt6Keychain` 仅在活动 Qt 6 位于 `/usr` 或 `/usr/local` 时复用系统库，使用独立 Qt 6 SDK（或 Windows / macOS / `--system_deps=n`）时由 xmake 静态构建 `qt6keychain 0.18.0` 以避免 ABI 冲突。[ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools)、`lexbor` 与 `rapidfuzz-cpp` 均由 xmake 自动拉取并构建。

Debug 构建并运行：

```bash
xmake f -m debug -y
xmake build
xmake run
```

Release 构建：

```bash
xmake f -m release -y
xmake build
xmake run
```

指定自定义 Qt 6 SDK 路径（Linux / Windows / macOS 通用）：

```bash
xmake f -m release --qt=/path/to/Qt/6.12.x/gcc_64 -y
xmake build
```

运行离线测试、格式检查、SPDX 检查与静态分析：

```bash
xmake test -v
xmake format-check
xmake spdx-check
xmake lint
```

## 免责声明与协议

本软件仅用于聚合检索用户配置的公开索引站与元数据接口。请仅访问依法有权获取的资源；因学习、测试或研究下载的文件请在 24 小时内删除，法律责任由使用者自行承担。

本项目以 GNU Affero General Public License v3.0（AGPL-3.0-or-later）开源，详见 [LICENSE](LICENSE)。
