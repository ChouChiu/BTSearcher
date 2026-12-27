# BTSearcher

<p align="center">
  <strong>跨平台多站点 BitTorrent / 磁力链接聚合搜索桌面客户端（C++23 + Qt6）</strong><br/>
  <strong>Cross-Platform Multi-Site BitTorrent &amp; Magnet Aggregator Desktop Client (C++23 + Qt6)</strong>
</p>

<p align="center">
  <img alt="License: AGPL v3.0" src="https://img.shields.io/badge/License-AGPL%20v3.0-blue.svg" />
  <img alt="C++23" src="https://img.shields.io/badge/C%2B%2B-23-00599C.svg" />
  <img alt="Qt6" src="https://img.shields.io/badge/Qt-6-41CD52.svg" />
</p>

---

> [!CAUTION]
> **法律免责声明 / Legal Disclaimer**
>
> **中文：** 本软件仅作为第三方公开元数据与 BitTorrent 索引站的聚合搜索工具，**不托管、不存储、不上传、不分发**任何音视频、电子书、软件或受版权保护的文件。使用本软件时，您**必须**仅搜索和获取您依法有权访问的合法授权内容（如公版资源、开源软件、遵循 Creative Commons 协议或已获合法授权的内容）。任何出于技术学习、测试或研究目的下载的文件，**必须在下载后 24 小时内彻底删除**，严禁用于商业用途或未经授权的二次分发。使用者需自行承担因使用本软件产生的一切法律责任。
>
> **English:** BTSearcher is solely a search aggregator for user-configured third-party BitTorrent indexes and metadata APIs. It does **not** host, store, upload, or distribute any media files, books, software, or copyrighted content. You **MUST** only search for, access, and obtain content that you are legally authorized to access. Any files downloaded for technical evaluation, study, or research purposes **MUST be permanently deleted within 24 hours of download**. Commercial use or unauthorized redistribution is strictly prohibited. The user bears sole legal responsibility for all actions taken with this software.

---

## 简介 / Overview

**BTSearcher** 是一款基于现代 **C++23** 与 **Qt6 Widgets** 构建的开源桌面应用，采用 **Feature-Driven（按功能域划分）** 架构，支持并发聚合搜索多个主流 BT / 磁力 / 电子书 / 游戏 / 动漫索引站，内置元数据 ID 识别解析、多维度智能提取与复合排序筛选、RuTracker 多模式登录鉴权、明暗主题切换与中英双语国际化。

**BTSearcher** is an open-source desktop client built with modern **C++23** and **Qt6 Widgets** following a **Feature-Driven** architecture. It concurrently searches multiple BitTorrent, magnet, e-book, game, and anime indexers, featuring automatic metadata ID resolution, intelligent release quality parsing, multi-column composite sorting and filtering, multi-mode RuTracker authentication, light/dark theming, and Chinese/English localization.

---

## 核心特性 / Feature Highlights

### 1. 18 大内置站点引擎 + 自定义 Torznab / 18 Built-in Indexers + Custom Torznab
- **影视剧 / Movies & TV:**
  - **YTS**（`movies-api.accel.li` 电影高清 API，自带评分与 IMDb ID，原生支持 IMDb ID 直搜）
  - **EZTV**（美剧/剧集索引，支持 IMDb ID 直连 JSON API 与关键词 HTML 搜索）
- **动漫 / Anime:**
  - **Nyaa**（全球动漫/字幕组 RSS XML 解析）
  - **Mikan (蜜柑计划)**（中文番剧 RSS 解析，自动提取 40 位 infoHash 与磁力链接）
  - **DMHY (动漫花园)**（中文动漫资源 RSS 解析）
  - **AcgnX (末日动漫)**（中文动漫/漫画资源 RSS 解析，支持描述文本体积提取）
  - **AnimeGarden**（动漫花园聚合镜像 RSS Feed）
- **游戏 / Games:**
  - **FitGirl Repacks**（WordPress REST API 解析游戏版本、DLC 与压制体积）
  - **DODI Repacks**（WordPress REST API 解析游戏版本、DLC 与压制体积）
  - **ByrutGame**（俄区 PC 游戏搜索建议 API + 详情页版本、俄语体积、Steam 好评率及种子链接按需解析）
- **图书与归档 / Books & Archives:**
  - **LibGen**（图书/学术文献表格解析，支持 ISBN 直搜）
  - **Internet Archive**（互联网档案馆公版书籍/影音/软件高级检索 API，支持 ISBN 直搜与官方 `.torrent` 下载）
- **综合与聚合 / General & Aggregators:**
  - **RuTracker**（完整支持 CP1251 编解码、账号密码 + CAPTCHA 验证码登录、内置 WebEngine 浏览器登录、手动 Cookie 导入、`dl.php` 鉴权种子下载与详情页磁力按需解析）
  - **The Pirate Bay**（`apibay.org` JSON API，原生支持 IMDb ID 直搜）
  - **1337x**（HTML 解析与详情页磁力链接按需获取及缓存）
  - **Knaben**（多源聚合器 JSON API）
  - **Torrents-CSV**（轻量高速开放种子索引 JSON API）
  - **SolidTorrents**（多分类综合种子搜索 API，支持验证徽章识别）
- **通用 Torznab 支持 / Generic Torznab Support:** 支持在设置中添加任意数量的 **Jackett / Prowlarr** Torznab 端点，自动解析 `torznab:attr`（做种数、连接数、大小、IMDb ID、评分、磁力链接等）。

### 2. 元数据 ID 智能识别与解析 / Metadata ID Search
直接在搜索栏输入或粘贴以下任意标识符/链接，客户端将自动识别并解析元数据（带本地 SQLite 7 天缓存）：
- **IMDb:** `tt0137523`、`imdb:tt0137523`、`https://www.imdb.com/title/tt0137523/`（自动串联 TMDb Find → OMDb → IMDb Suggestion 免密钥兜底）
- **TMDb:** `tmdb:550`、`tmdb:movie:550`、`tmdb:tv:1399`、`https://www.themoviedb.org/movie/550`
- **Bangumi (番组计划):** `bgm:400602`、`bangumi:400602`、`https://bgm.tv/subject/400602`、`https://chii.in/subject/400602`（**免 API Key**，自动获取中文名、原名、别名、评分、封面与标签）
- **ISBN-10 / ISBN-13:** 自动校验校验位，调用 OpenLibrary API 解析书名与作者
- **Steam AppID:** `steam:1245620`、`https://store.steampowered.com/app/1245620/`，调用 Steam Store API

### 3. 智能质量提取与多列复合排序 / Smart Parsing & Multi-Column Composite Sorting
- 自动从标题中提取并评分：
  - **视频质量 / Video Quality:** `4320p/8K > 2160p/4K REMUX DV > 2160p WEB-DL > 1080p BluRay > 720p > SD > CAM`
  - **音频质量 / Audio Quality:** `TrueHD Atmos 7.1 > DTS:X > TrueHD > DTS-HD MA 5.1 > FLAC > DDP 5.1 > DTS > AC3 > AAC 2.0 > MP3`
  - **版本与格式 / Version & Edition:** 语义化版本号自然排序（`v1.10 > v1.2`）、电影版本（`Director's Cut`、`IMAX`、`Extended`）、游戏版本（`GOTY`、`FitGirl Repack`）、电子书格式（`EPUB`、`PDF`、`AZW3`）
- **主排序 + 次排序复合排序 / Primary + Secondary Composite Sorting:** 支持按 **版本 (Version)、文件大小 (Size)、做种数 (Seeders)、上传时间 (Upload Time)、评分 (Rating)、视频质量 (Video Quality)、音频质量 (Audio Quality)、标题 (Title)、站点 (Site)** 升序或降序组合排序；缺失或未评分项（如 `-1.0`）在升序与降序下**始终排在末尾**。
- **高级实时筛选 / Advanced Live Filtering:** 关键词二次过滤、站点筛选、最低做种数、文件大小区间（最小/最大）、最低视频/音频质量门槛、仅看有评分条目，一键重置筛选。

### 4. 现代化桌面体验 / Modern Desktop UX
- **外观主题 / Themes:** 内置精致的浅色（Light）与深色（Dark）QSS 样式表，支持跟随系统（System）即时切换。
- **国际化 / i18n:** 完整支持简体中文（`zh_CN`）与英文（`en_US`）运行时无缝切换。
- **收藏与历史 / Favorites & History:** SQLite 本地持久化搜索历史与收藏夹（支持备注编辑）。
- **安全凭据存储 / Secure Credentials:** 优先使用系统密钥链（Qt6Keychain），无密钥链环境自动降级为 `0600` 权限受限的本地回退文件。
- **合规免责机制 / Compliance Guardrails:** 首次启动强制阅读并勾选确认免责声明，主界面常驻合规提示横幅，复制磁力或下载种子时提供合规提醒。

---

## 项目架构 / Feature-Driven Architecture

```text
BTSearcher/
├── CMakeLists.txt                     # 根构建配置 (C++23, Qt6, GTest)
├── LICENSE                            # GNU AGPL v3.0 完整协议文本
├── README.md                          # 中英双语说明文档
├── resources/
│   ├── icons/                         # SVG 矢量图标资源
│   ├── styles/                        # light.qss / dark.qss 主题样式表
│   └── resources.qrc                  # Qt 资源清单
├── translations/                      # zh_CN / en_US 国际化翻译文件 (.ts)
├── src/
│   ├── shared/                        # 跨功能共享层 (域模型、网络、编解码、存储、安全)
│   │   ├── domain/                    # Category, TorrentResult, MetadataInfo, SearchQuery, SiteConfig
│   │   ├── encoding/                  # Cp1251Codec (Windows-1251 <-> UTF-8 与百分号编码)
│   │   ├── net/                       # HttpClient, SiteCookieJar, HtmlDocument (Gumbo)
│   │   ├── security/                  # CredentialStore (Qt6Keychain + 0600 回退)
│   │   └── storage/                   # AppDatabase (SQLite Schema 管理)
│   ├── features/                      # 独立功能域模块
│   │   ├── metadata/                  # MetadataIdParser, ReleaseMetadataParser, MetadataResolver
│   │   ├── auth/                      # AuthService, CaptchaDialog, WebLoginDialog
│   │   ├── providers/                 # ISiteProvider, ProviderRegistry 及 18 内置站 + Torznab 实现
│   │   │   ├── rutracker/             # RuTrackerProvider
│   │   │   ├── piratebay/             # PirateBayProvider
│   │   │   ├── yts/                   # YtsProvider
│   │   │   ├── tv/                    # EztvProvider
│   │   │   ├── x1337/                 # Provider1337x
│   │   │   ├── nyaa/                  # NyaaProvider
│   │   │   ├── anime/                 # MikanProvider, AnimeRssProvider (DMHY/AcgnX/AnimeGarden)
│   │   │   ├── books/                 # LibGenProvider, InternetArchiveProvider
│   │   │   ├── games/                 # FitGirlProvider, DodiProvider, ByrutGameProvider
│   │   │   ├── aggregator/            # KnabenProvider, TorrentsCsvProvider, SolidTorrentsProvider
│   │   │   └── torznab/               # TorznabProvider
│   │   ├── search/                    # SearchOrchestrator, TorrentTableModel, TorrentProxyModel, UI 组件
│   │   ├── library/                   # LibraryRepository, FavoritesWidget, HistoryWidget
│   │   ├── settings/                  # SettingsService, SettingsDialog
│   │   └── disclaimer/                # DisclaimerService, DisclaimerDialog, DisclaimerBanner
│   ├── app/                           # 应用装配层 (AppContext, MainWindow, AboutDialog, ThemeManager)
│   └── main.cpp                       # 应用入口 (首次启动免责声明校验与主窗口启动)
└── tests/                             # GTest + Qt6Test 离线自动化测试套件与 Fixtures
    ├── fixtures/                      # 19 站点引擎及 8 个元数据 API 离线测试样本
    ├── shared/                        # test_shared.cpp
    ├── metadata/                      # test_metadata.cpp
    ├── providers/                     # test_providers.cpp
    ├── search/                        # test_torrent_proxy_model.cpp
    ├── library/                       # test_library_and_disclaimer.cpp
    └── ui/                            # test_gui_smoke.cpp (Qt6Test 无头冒烟测试)
```

---

## 构建与测试 / Build & Test Instructions

### 环境依赖 / Prerequisites
- **Compiler:** C++23 兼容编译器（GCC 13+ / Clang 16+ / MSVC 19.36+）
- **Build Tools:** CMake >= 3.21, Ninja, pkg-config（可选：`ccache`、`clang-format`、`clang-tidy`）
- **Qt6:** `Core`, `Gui`, `Widgets`, `Network`, `Sql`, `Concurrent`, `Xml`, `WebEngineWidgets`, `LinguistTools`, `Test`
- **Third-Party Libraries（支持系统包管理器或 vcpkg 清单双模式）:**
  - `Qt6Keychain` (`qt6keychain` / vcpkg `qtkeychain-qt6`)
  - `pugixml`
  - `gumbo` (`libgumbo-dev` / `gumbo-parser` / vcpkg `gumbo`)
  - `GTest` (`libgtest-dev` / `gtest`，用于构建自动化测试)

> [!TIP]
> **关于 vcpkg 与 Qt6 / QtWebEngine：** 本项目提供 `vcpkg.json` 与 `CMakePresets.json` 双模式支持。使用 vcpkg 时建议由 vcpkg 自动拉取 `pugixml`、`gumbo`、`qtkeychain-qt6` 与 `gtest`，而 **Qt6（尤其是 `QtWebEngine`）建议通过系统包管理器或 Qt Online Installer 安装**，以避免 vcpkg 从源码编译 Chromium 耗时数小时。

### 编译构建 / Configure & Build (CMake Presets)

#### 方式 A：系统依赖模式（推荐 Linux 发行版）/ System Packages Mode
```bash
cmake --preset system-debug
cmake --build --preset system-debug -j$(nproc)
# 或构建 Release 版本（输出至 build-release/btsearcher）：
# cmake --preset system-release && cmake --build --preset system-release -j$(nproc)
```

#### 方式 B：vcpkg 清单模式（推荐 Windows / macOS）/ vcpkg Manifest Mode
```bash
export VCPKG_ROOT=/path/to/vcpkg
cmake --preset vcpkg-debug
cmake --build --preset vcpkg-debug -j$(nproc)
```

### 运行应用程序 / Run Application

```bash
./build/btsearcher
```

### 运行全部离线单元测试与 GUI 冒烟测试 / Run Automated Tests

```bash
ctest --preset system-debug
```

所有测试均使用 `tests/fixtures/` 中的本地离线样本运行，不依赖外网连接，预设已内置 `QT_QPA_PLATFORM=offscreen` 与失败输出选项。

### 代码格式化、静态检查与 Pre-commit / Formatting, Linting & CI

```bash
# 格式化全部 C++ 源文件 (src/ 与 tests/)
cmake --build build --target format

# 校验代码格式（CI 同款）
cmake --build build --target format-check

# 运行 clang-tidy 静态检查（自动调用 run-clang-tidy 多核并行）
cmake --build build --target lint

# 可选：启用编译期 clang-tidy 预设
cmake --preset system-lint && cmake --build --preset system-lint -j$(nproc)

# 可选：安装本地 Git pre-commit 钩子（格式检查、YAML/JSON 校验、SPDX 协议头检查）
pre-commit install
```

---

## 开源协议 / License

本项目采用 **GNU Affero General Public License v3.0 (GNU AGPL v3.0)** 开源协议发布。详情请参阅根目录下的 [LICENSE](LICENSE) 文件。

This project is licensed under the **GNU Affero General Public License v3.0 (GNU AGPL v3.0)**. See the [LICENSE](LICENSE) file for the full license text.

> Copyright (C) BTSearcher Contributors.
> This program is free software: you can redistribute it and/or modify it under the terms of the GNU Affero General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version.
