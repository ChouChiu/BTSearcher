# BTSearcher

跨平台 BitTorrent、磁力链接与公开资源聚合搜索桌面客户端，使用 C++23、Qt 6 Widgets 与 Fluent 风格 UI 组件库 [ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools) 构建。

[English](README.en.md)

## 主要能力

- 并发检索 50 个免登录、无 Cloudflare 拦截的公开数据源，并支持添加自定义 Torznab（Jackett / Prowlarr）端点。
- 直接在搜索框输入作品 ID 或网页链接（IMDb、TMDb、Bangumi、AniList、VNDB、ISBN-10/13、Steam AppID），自动解析标题与别名并缓存 7 天。
- 从发布标题提取分辨率、压制来源、HDR、音轨、版本号、字幕组与季集信息，支持主次组合排序、关键词二次筛选与字幕组分组视图。
- 提供本地 SQLite 收藏夹与搜索历史，API Key 与代理密码保存在系统密钥链中。
- 支持全局与单站代理配置、站点连通性测试、跟随系统/浅色/深色主题、中英文实时切换与完整键盘操作。

## 内置数据源

所有内置站点均免登录访问，可在设置中调整镜像地址或单独开关：

- 影视：YTS、EZTV、YYeTs（人人影视归档）、PeerTube（Sepia Search）、Torrentio（IMDb 直搜）
- 动漫：Nyaa、Mikan、DMHY、AniBT、ANi（ani.rip）、Bangumi.moe、AnimeTosho、NekoBT、Tsukihime、SeaDex、AcgnX、AcgnX Global、AnimeGarden、ACG.RIP、KissSub、SubsPlease、TokyoTosho
- 游戏与主机 ROM：FitGirl Repacks、DODI Repacks、FreeGOGPCGames、SteamRIP、ByrutGame、ByXatab、Vimm's Lair、hShop（3DS）
- 书籍、漫画与论文：Internet Archive、Project Gutenberg、LibriVox、AudiobookBay、LibGen、Standard Ebooks、arXiv、GetComics
- 音乐与音频：Metal-Tracker、ccMixter
- 综合索引：The Pirate Bay、RuTor、TheRARBG、TorrentDownloads、Knaben、Torrents-CSV、SolidTorrents、BT4G、LimeTorrents
- NSFW：Sukebei Nyaa（默认关闭，可在设置中开启）

## 元数据 ID 检索示例

- IMDb：`tt0137523`、`imdb:tt0137523` 或 IMDb 作品页链接
- TMDb：`tmdb:550`、`tmdb:movie:550`、`tmdb:tv:1399`（需配置 TMDb API Key）
- Bangumi：`bgm:400602`、`bangumi:400602` 或 `bgm.tv` 链接
- AniList：`anilist:154587`、`anilist:manga:105398` 或 `anilist.co` 链接
- VNDB：`vndb:v17` 或 `vndb.org/v17` 链接
- ISBN：有效 ISBN-10 / ISBN-13
- Steam：`steam:1245620` 或 Steam 商店链接

## 常用快捷键

- `Ctrl+F` / `Ctrl+L`：聚焦搜索框
- `Ctrl+Shift+F`：聚焦二次筛选框
- `F5`：重新搜索；`Esc`：取消当前搜索
- `Ctrl+1` / `Ctrl+2` / `Ctrl+3`：切换搜索、收藏夹、历史记录
- `Ctrl+G`：切换列表视图与字幕组分组视图
- `Ctrl+Shift+D`：显示或隐藏右侧详情面板
- `Ctrl+C`：复制选中项磁力链接（支持多选批量复制）
- `Ctrl+O` / `Enter`：调起外部 BT 客户端或执行主操作
- `Ctrl+D`：收藏或取消收藏选中项
- `Shift+F10`：打开当前项右键菜单
- `Ctrl+,`：打开设置；`F1`：查看快捷键列表

## 构建与运行

需要支持 C++23 的编译器（GCC 13+ / Clang 16+ / MSVC 19.36+）、CMake >= 3.21、Ninja、Qt 6（Core、Gui、Widgets、WidgetsPrivate、Network、Sql、LinguistTools、Test）以及 Qt6Keychain、pugixml、spdlog、nlohmann_json、re2。界面组件库 [ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools) 以及 `lexbor`、`rapidfuzz-cpp` 支持系统包发现或通过 CMake FetchContent 自动拉取。

Linux 系统包构建：

```bash
cmake --preset system-debug
cmake --build --preset system-debug -j$(nproc)
./build/btsearcher
```

Release 构建（输出位于 `./build-release/btsearcher`）：

```bash
cmake --preset system-release
cmake --build --preset system-release -j$(nproc)
```

使用 vcpkg 清单构建（Windows / macOS）：

```bash
export VCPKG_ROOT=/path/to/vcpkg
cmake --preset vcpkg-debug
cmake --build --preset vcpkg-debug -j$(nproc)
```

运行离线测试与静态检查：

```bash
ctest --preset system-debug --output-on-failure
cmake --build build --target format-check
cmake --build build --target lint
```

## 免责声明与协议

本软件用于聚合检索用户配置的公开索引站与元数据接口。请仅访问依法有权获取的资源；因学习、测试或研究下载的文件请在 24 小时内删除，法律责任由使用者自行承担。

本项目以 GNU Affero General Public License v3.0（AGPL-3.0-or-later）开源，详见 [LICENSE](LICENSE)。
