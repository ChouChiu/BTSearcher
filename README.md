# BTSearcher

跨平台 BitTorrent 与磁力链接聚合搜索桌面客户端，基于 C++23 与 Qt 6 Widgets 构建。

[English](README.en.md)

## 免责声明

本软件仅用于聚合查询用户配置的第三方公开索引站与元数据接口，不托管、不存储、不上传、不分发任何音视频、书籍、软件或其他受版权保护的文件。使用者须仅搜索和获取依法有权访问的内容（如公版资源、开源软件或已获合法授权的文件）。出于技术学习、测试或研究目的下载的文件须在 24 小时内删除，不得用于商业用途或二次分发。使用本软件产生的一切法律责任由使用者自行承担。

## 功能概览

- 并发搜索 27 个免登录、无 Cloudflare 拦截的内置站点，并支持自定义 Torznab（Jackett / Prowlarr）端点。
- 元数据 ID 自动识别与解析（带 7 天本地 SQLite 缓存）：IMDb、TMDb、Bangumi、AniList、VNDB、ISBN-10/13、Steam AppID。
- 自动解析标题中的视频分辨率/来源/HDR、音频编码/声道、语义化版本号、字幕组与季/集信息。
- 主排序与次排序组合排序、实时二次筛选、按字幕组分组视图。
- 本地 SQLite 收藏夹与搜索历史，系统密钥链（Qt6Keychain）保存 API Key 与代理密码。
- 键盘优先操作与无障碍支持（快捷键速查 `F1`、多选批量复制磁力、窗体与列宽状态持久化）。
- 设置页支持单站与批量连通性测试、全局/单站代理切换、跟随系统/浅色/深色主题及中英文实时切换。

## 内置数据源

所有内置站点均无需账号登录，可直接在设置页修改镜像地址或测试连通性。

| 分类 | 站点 | 说明 |
| :--- | :--- | :--- |
| 影视 | YTS, EZTV | 高清电影与剧集索引，支持 IMDb ID 直搜 |
| 动漫 | Nyaa, Mikan, DMHY, AcgnX, AnimeGarden, ACG.RIP, KissSub, SubsPlease, TokyoTosho | 中英日动漫、字幕组 RSS 与 JSON 接口 |
| 游戏 | FitGirl Repacks, DODI Repacks, ByrutGame, ByXatab | PC 游戏压制包与种子索引，按需解析详情页链接 |
| 图书与有声书 | Internet Archive, Project Gutenberg, LibriVox, AudiobookBay | 互联网档案馆（支持 ISBN 直搜）、公版电子书/有声书与有声书种子 |
| 综合 | The Pirate Bay, Knaben, Torrents-CSV, SolidTorrents, BitSearch, BT4G, LimeTorrents | 多分类综合种子与 DHT 索引 |
| NSFW | Sukebei Nyaa | 默认关闭，需在设置或站点菜单手动启用 |

除内置站点外，可在「设置 -> 搜索站点」中添加任意数量的 Torznab 端点。

## 元数据 ID 检索

直接在搜索框输入以下标识符或网页链接，程序会自动查询对应标题与别名：

- IMDb：`tt0137523`、`imdb:tt0137523` 或 IMDb 作品链接（按 TMDb -> OMDb -> IMDb Suggestion 顺序回退）
- TMDb：`tmdb:550`、`tmdb:movie:550`、`tmdb:tv:1399` 或 TMDb 链接（需填写 TMDb API Key）
- Bangumi：`bgm:400602`、`bangumi:400602` 或 `bgm.tv` / `chii.in` 链接（免 Key）
- AniList：`anilist:154587`、`anilist:manga:105398` 或 `anilist.co` 链接（免 Key）
- VNDB：`vndb:v17`、`vndb:17` 或 `vndb.org/v17` 链接（免 Key）
- ISBN：ISBN-10 或 ISBN-13（校验位通过后调用 OpenLibrary，免 Key）
- Steam：`steam:1245620` 或 Steam 商店链接（免 Key）

## 常用快捷键

- `Ctrl+F` / `Ctrl+L`：聚焦搜索框
- `Ctrl+Shift+F`：聚焦二次筛选框
- `F5`：重新搜索；`Esc`：取消搜索或关闭错误横幅
- `Ctrl+1` / `Ctrl+2` / `Ctrl+3`：切换搜索结果、收藏夹、搜索历史标签页
- `Ctrl+G`：切换列表视图与字幕组分组视图
- `Ctrl+Shift+D`：显示或隐藏右侧详情面板
- `Ctrl+C`：复制选中项磁力链接（结果表支持多选批量复制）
- `Ctrl+O` / `Enter`：调起外部 BT 客户端或执行主操作
- `Ctrl+D`：收藏或取消收藏当前项
- `Ctrl+,`：打开设置；`F1`：查看全部快捷键

## 目录结构

```text
src/
├── shared/          域模型、日志 (spdlog)、HTTP/Cookie/HTML (Gumbo)、密钥链、SQLite 数据库
├── features/
│   ├── metadata/    元数据 ID 识别、SQLite 缓存、JSON 解析 (nlohmann_json)、标题质量解析 (RE2)
│   ├── providers/   站点接口、共享基类与工具、27 个内置站点与 Torznab 实现
│   ├── search/      并发编排、表格/代理/分组模型、自定义渲染代理、搜索与详情界面
│   ├── library/     收藏夹与搜索历史仓库及界面
│   ├── settings/    配置读写与设置对话框（含连通性测试）
│   └── disclaimer/  免责声明状态与弹窗/横幅
├── app/             主窗口、操作控制器、UI 状态持久化、主题与快捷键弹窗
└── main.cpp         程序入口
tests/               GTest 与 Qt6Test 离线单元测试与界面冒烟测试
translations/        简体中文与英文翻译源文件 (.ts)
```

## 依赖与构建

### 环境要求

- 支持 C++23 的编译器（GCC 13+ / Clang 16+ / MSVC 19.36+）
- CMake >= 3.21、Ninja、pkg-config
- Qt 6：`Core`、`Gui`、`Widgets`、`Network`、`Sql`、`LinguistTools`、`Test`
- 第三方库：`Qt6Keychain`、`pugixml`、`gumbo`、`spdlog`、`nlohmann_json`、`re2`、`GTest`（测试用）

### 使用系统包构建（Linux）

```bash
cmake --preset system-debug
cmake --build --preset system-debug -j$(nproc)
./build/btsearcher
```

构建 Release 版本（产物位于 `./build-release/btsearcher`）：

```bash
cmake --preset system-release
cmake --build --preset system-release -j$(nproc)
```

### 使用 vcpkg 清单构建（Windows / macOS）

```bash
export VCPKG_ROOT=/path/to/vcpkg
cmake --preset vcpkg-debug
cmake --build --preset vcpkg-debug -j$(nproc)
```

### 测试与代码检查

所有测试均基于 `tests/fixtures/` 本地样本离线运行，不访问外网：

```bash
ctest --preset system-debug
cmake --build build --target format-check
cmake --build build --target lint
```

## 开源协议

本项目基于 GNU Affero General Public License v3.0（AGPL-3.0-or-later）发布，完整协议见 [LICENSE](LICENSE)。
