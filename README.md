# BTSearcher

跨平台 BitTorrent、磁力链接与公开资源聚合搜索桌面客户端，使用 C++23、Qt 6 Widgets 和 [ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools) 构建。

[English](README.en.md)

## 主要能力

- 并发检索 66 个免登录公开数据源（56 个默认启用，10 个可在设置中按需开启），支持接入任意数量的自定义 Torznab（Jackett / Prowlarr）端点。
- 按 12 个资源分类精准分发查询：全部、电影、剧集、动漫、游戏、书籍、漫画、有声书、音乐、软件、数据集、其他。
- 在搜索框直接输入作品 ID 或网页链接（IMDb、TMDb、豆瓣、TVMaze、Bangumi、AniList、VNDB、Open Library、MangaDex、ISBN-10/13、Steam、Deezer、Apple Music / iTunes 或 `music:` 查询），自动解析作品标题与多语言别名并缓存 7 天。
- 从发布标题提取分辨率、压制来源、HDR、音轨、版本号、发布组与季集信息，提供主次组合排序、关键词二次筛选、跨站 InfoHash 去重和发布组分组视图。
- 使用 SQLite（SQLiteCpp）本地保存收藏夹、搜索历史与元数据缓存，通过 Qt6Keychain 将 API Key 与代理密码存入系统密钥链。
- 支持全局与单站代理配置、站点连通性检测、跟随系统/浅色/深色主题（含高对比度适配）、中英文实时切换、屏幕阅读器语义朗读与全键盘操作。

## 内置数据源

所有内置站点均可在设置中调整镜像地址或单独开关：

- 电影与剧集：YTS、EZTV、showRSS、YYeTs（人人影视归档）、PeerTube（Sepia Search）、Torrentio（IMDb）、Public Domain Torrents
- 动漫：Nyaa、Mikan（蜜柑计划）、DMHY（动漫花园）、Bangumi.moe（萌番组）、AnimeTosho、NekoBT、SeaDex、SubsPlease、Comicat（漫猫动漫）；设置中按需开启：AniBT、ANi（ani.rip）、Tsukihime、AcgnX（末日动漫）、AcgnX Global、AnimeGarden、ACG.RIP、KissSub（爱恋动漫）、MioBT
- 游戏与主机 ROM：FitGirl Repacks、DODI Repacks、FreeGOGPCGames、SteamRIP、ByrutGame、ByXatab、Vimm's Lair（主机 ROM）、hShop（3DS）
- 书籍、漫画与有声书：Internet Archive、Project Gutenberg、Open Library、维基文库（中文）、Standard Ebooks、LibGen、arXiv、MangaDex、GetComics、LibriVox、AudiobookBay
- 音乐与音频：NNM-Club、ccMixter、Free Music Archive、OpenGameArt
- 软件与数据集：LinuxTracker、DistroWatch（发行版种子）、F-Droid、Flathub、Academic Torrents、Zenodo、Hugging Face Datasets
- 综合索引：The Pirate Bay、RuTor、MegaPeer、TheRARBG、TorrentDownloads、Knaben、Torrents-CSV、BitSearch（SolidTorrents）、BT4G、LimeTorrents
- NSFW：Sukebei Nyaa（可在设置中按需开启）

## 元数据 ID 检索示例

以下来源均支持直接解析，配置可选的 TMDb / OMDb API Key 可获取更完整的影视海报与评分：

- IMDb：`tt0137523`、`imdb:tt0137523` 或 IMDb 作品页链接
- TMDb：`tmdb:550`、`tmdb:movie:550`、`tmdb:tv:1399` 或 `themoviedb.org` 链接
- 豆瓣：`douban:1292052`、`douban:movie:1292052`、`douban:book:1007305` 或 `douban.com/subject/...` 链接
- TVMaze：`tvmaze:82` 或 `tvmaze.com/shows/82` 链接
- Bangumi：`bgm:400602`、`bangumi:400602` 或 `bgm.tv` / `bangumi.tv` / `chii.in` 链接
- AniList：`anilist:154587`、`anilist:manga:105398` 或 `anilist.co` 链接
- VNDB：`vndb:v17` 或 `vndb.org/v17` 链接
- Open Library：`openlibrary:OL45883W` 或 `openlibrary.org/works/...` 链接
- MangaDex：`mangadex:<uuid>` 或 `mangadex.org/title/...` 链接
- ISBN：有效 ISBN-10 / ISBN-13 或 `isbn:...`
- Steam：`steam:1245620`、`steamappid:1245620` 或 Steam 商店链接
- 音乐（Deezer / Apple Music / iTunes）：`deezer:album:<id>`、`deezer:track:<id>`、`deezer.com` 链接、`itunes:<id>`、`music.apple.com` 链接或 `music:<关键词>`

## 常用快捷键

- `Ctrl+F` / `Ctrl+L`：聚焦搜索框（在收藏夹/历史页聚焦页内筛选框）
- `Ctrl+Shift+F`：聚焦结果二次筛选框
- `F5`：重新搜索；`Esc`：取消当前搜索或关闭浮层
- `F6` / `Shift+F6`：在搜索栏、筛选栏、结果列表与详情面板之间顺/逆向循环焦点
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

需要支持 C++23 的编译器（GCC 13+ / Clang 16+ / MSVC 19.36+）、[xmake](https://xmake.io) >= 2.9，以及 Qt 6.9+（`Core`、`Gui`、`Widgets`、`CorePrivate`、`GuiPrivate`、`WidgetsPrivate`、`Network`、`LinguistTools`、`Test`；在 Linux 上从源码构建 `Qt6Keychain` 时还需 `QtDBus` 与 `libsecret-1`）。

Linux 默认启用 `--system_deps=y`，通过 `pkg-config` 复用系统 `pugixml`、`spdlog`、`nlohmann_json`、`re2`、`sqlite3` 与 `gtest`；`ElaWidgetTools`、`lexbor`、`rapidfuzz`、`cppcodec`、`ada`、`sqlitecpp` 与 `qt6keychain` 由 xmake 自动拉取并构建。

```bash
xmake f -m debug -y
xmake build
xmake run
```

Release 构建与自定义 Qt 6 SDK 路径：

```bash
xmake f -m release --qt=/path/to/Qt/6.12.x/gcc_64 -y
xmake build
```

离线测试、格式化、SPDX 检查与静态分析：

```bash
xmake test -v
xmake format-check
xmake spdx-check
xmake lint
```

## 免责声明与协议

本软件用于聚合检索用户配置的公开索引站与元数据接口。请仅访问依法有权获取的资源；因学习、测试或研究下载的文件请在 24 小时内删除，法律责任由使用者自行承担。

本项目以 GNU Affero General Public License v3.0（AGPL-3.0-or-later）开源，详见 [LICENSE](LICENSE)。
