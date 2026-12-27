# BTSearcher

Cross-platform desktop client for searching public BitTorrent indexers and magnet links, written in C++23 with Qt 6 Widgets.

[简体中文](README.md)

## Legal Disclaimer

BTSearcher is a search aggregator for user-configured third-party public indexers and metadata APIs. It does not host, store, upload, or distribute any media files, books, software, or copyrighted material. Use this software only to search and access content you are legally authorized to obtain (such as public-domain works, open-source software, or licensed releases). Any files downloaded for technical evaluation, study, or research must be deleted within 24 hours. Commercial use and unauthorized redistribution are prohibited. The user is solely responsible for all actions taken with this software.

## Overview

- Concurrent search across 27 login-free, zero-Cloudflare built-in indexers plus custom Torznab endpoints (Jackett / Prowlarr).
- Metadata ID parsing and lookup with a 7-day SQLite cache: IMDb, TMDb, Bangumi, AniList, VNDB, ISBN-10/13, and Steam AppID.
- Title metadata extraction for video resolution/source/HDR, audio codec/channels, version sorting, release groups, and episode numbers.
- Primary and secondary composite sorting, live result filtering, and release-group tree view.
- Local SQLite favorites and search history, with API keys and proxy passwords stored via Qt6Keychain.
- Keyboard-first navigation and screen-reader accessibility (`F1` shortcut reference, multi-row magnet copy, persisted window and column layout).
- Built-in site connectivity tester, global/per-site proxy routing, System/Light/Dark themes, and runtime Chinese/English switching.

## Built-in Data Sources

All built-in indexers work without account login. Base URLs, mirrors, and connectivity checks can be configured in Settings.

| Category | Sites | Notes |
| :--- | :--- | :--- |
| Movies & TV | YTS, EZTV | Movie and TV indexes with direct IMDb ID lookup |
| Anime | Nyaa, Mikan, DMHY, AcgnX, AnimeGarden, ACG.RIP, KissSub, SubsPlease, TokyoTosho | English, Japanese, and Chinese anime RSS/JSON feeds |
| Games | FitGirl Repacks, DODI Repacks, ByrutGame, ByXatab | PC game repacks and torrent indexes with on-demand link resolution |
| Books & Audiobooks | Internet Archive, Project Gutenberg, LibriVox, AudiobookBay | Public-domain books/audiobooks (ISBN direct search on IA) and audiobook torrents |
| General | The Pirate Bay, Knaben, Torrents-CSV, SolidTorrents, BitSearch, BT4G, LimeTorrents | Multi-category torrent and DHT search indexes |
| NSFW | Sukebei Nyaa | Disabled by default; enable manually in Settings or the site selector |

Custom Torznab indexers can be added under Settings -> Search Sites.

## Metadata ID Lookup

Paste any supported ID or URL directly into the search bar to resolve canonical titles and search aliases:

- IMDb: `tt0137523`, `imdb:tt0137523`, or IMDb URL (TMDb -> OMDb -> keyless IMDb Suggestion fallback)
- TMDb: `tmdb:550`, `tmdb:movie:550`, `tmdb:tv:1399`, or TMDb URL (requires TMDb API key)
- Bangumi: `bgm:400602`, `bangumi:400602`, or `bgm.tv` / `chii.in` URL (keyless)
- AniList: `anilist:154587`, `anilist:manga:105398`, or `anilist.co` URL (keyless)
- VNDB: `vndb:v17`, `vndb:17`, or `vndb.org/v17` URL (keyless)
- ISBN: ISBN-10 or ISBN-13 validated by checksum via OpenLibrary (keyless)
- Steam: `steam:1245620` or Steam Store URL (keyless)

## Keyboard Shortcuts

- `Ctrl+F` / `Ctrl+L`: Focus search bar
- `Ctrl+Shift+F`: Focus quick filter input
- `F5`: Re-run search; `Esc`: Cancel active search or dismiss error banner
- `Ctrl+1` / `Ctrl+2` / `Ctrl+3`: Switch between Results, Favorites, and History
- `Ctrl+G`: Toggle list view and release-group view
- `Ctrl+Shift+D`: Show or hide detail panel
- `Ctrl+C`: Copy magnet link(s) for selected row(s)
- `Ctrl+O` / `Enter`: Open selected item in BitTorrent client or run primary action
- `Ctrl+D`: Toggle favorite for selected item
- `Ctrl+,`: Open Settings; `F1`: Open Keyboard Shortcuts reference

## Project Layout

```text
src/
├── shared/          Domain types, logging (spdlog), HTTP/Cookie/HTML (Gumbo), credentials, SQLite
├── features/
│   ├── metadata/    ID parser, SQLite cache, JSON parsers (nlohmann_json), title parser (RE2)
│   ├── providers/   Provider interface, shared helpers/base classes, 27 built-in sites + Torznab
│   ├── search/      Search orchestrator, table/proxy/group models, item delegate, search UI
│   ├── library/     Favorites and history repository and views
│   ├── settings/    Settings persistence and dialog with connectivity checks
│   └── disclaimer/  Legal disclaimer state, dialog, and banner
├── app/             Main window, action controller, UI state store, theming, dialogs
└── main.cpp         Application entry point
tests/               Offline GoogleTest unit suites and Qt6Test GUI smoke tests
translations/        Chinese (zh_CN) and English (en_US) translation sources (.ts)
```

## Dependencies & Build

### Prerequisites

- C++23 compiler (GCC 13+, Clang 16+, or MSVC 19.36+)
- CMake >= 3.21, Ninja, pkg-config
- Qt 6: `Core`, `Gui`, `Widgets`, `Network`, `Sql`, `LinguistTools`, `Test`
- Libraries: `Qt6Keychain`, `pugixml`, `gumbo`, `spdlog`, `nlohmann_json`, `re2`, `GTest` (for tests)

### System Packages (Linux)

```bash
cmake --preset system-debug
cmake --build --preset system-debug -j$(nproc)
./build/btsearcher
```

Release build (output at `./build-release/btsearcher`):

```bash
cmake --preset system-release
cmake --build --preset system-release -j$(nproc)
```

### vcpkg Manifest Mode (Windows / macOS)

```bash
export VCPKG_ROOT=/path/to/vcpkg
cmake --preset vcpkg-debug
cmake --build --preset vcpkg-debug -j$(nproc)
```

### Tests, Formatting, and Static Analysis

All automated tests run offline against local fixtures under `tests/fixtures/`:

```bash
ctest --preset system-debug
cmake --build build --target format-check
cmake --build build --target lint
```

## License

Licensed under the GNU Affero General Public License v3.0 (`AGPL-3.0-or-later`). See [LICENSE](LICENSE) for full terms.
